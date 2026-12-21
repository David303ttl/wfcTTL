// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "diagnostic_log_test_utils.h"
#include "test_utils.h"
#include "wav_test_utils.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include "app/session_manager.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library_index.h"
#include "ui/operations/analyze_operation.h"
#include "ui/operations/export_operation.h"
#include "ui/operations/operation_completion.h"
#include "ui/operations/reextract_operation.h"
#include "ui/operations/save_cycles_operation.h"
#include "ui/operations/selection_operation.h"
#include "ui/worker_coordinator.h"
#include "ui/workflow_chain_manager.h"
#include "ui/workflow_model.h"

namespace product = david303ttl::wfcTTL;
namespace ui = product::ui;
namespace operations = ui::operations;
namespace pipeline = product::pipeline;

namespace {

constexpr int kPeriodSamples = 256;
constexpr int kSourceCycles = 72;
constexpr int kTargetCount = 4;
constexpr int kChainCount = 1;
constexpr auto kCompletionTimeout = std::chrono::seconds(15);

struct HeadlessWorkflow
{
    uint64_t begin(const ui::WorkerOperation operation)
    {
        REQUIRE(workflow.beginOperation(operation));
        return worker.beginWorkerRun();
    }

    template <typename Operation, typename Result>
    Result run(const ui::WorkerOperation kind, typename Operation::Context context)
    {
        auto promise = std::make_shared<std::promise<Result>>();
        auto future = promise->get_future();
        context.externalCancelRequested = worker.workerCancellationCheck();
        context.onComplete = [promise](Result result) { promise->set_value(std::move(result)); };

        auto operation = std::dynamic_pointer_cast<Operation>(worker.operationFactory().create(kind));
        REQUIRE(operation);
        operation->setContext(std::move(context));
        REQUIRE(operation->canExecute(workflow.createSettingsSnapshot(), &workflow));
        worker.setActiveOperation(operation);
        operation->start();
        REQUIRE(future.wait_for(kCompletionTimeout) == std::future_status::ready);
        return future.get();
    }

    ui::WorkflowModel workflow;
    ui::WorkerCoordinator worker;
    product::app::SessionManager session;
    operations::OperationCompletion completion{workflow, worker, session};
};

operations::CycleSourceSnapshot makeSourceSnapshot(const operations::AnalysisData &analysis)
{
    operations::CycleSourceSnapshot source;
    REQUIRE(analysis.stableCycleIds.size() == analysis.detection.cycles.size());
    for (size_t index = 0; index < analysis.detection.cycles.size(); ++index)
    {
        const auto &cycle = analysis.detection.cycles[index];
        operations::CycleSourceItem item;
        const auto stableCycleId = ui::WorkflowChainManager::parseCycleIdFromLabel(analysis.stableCycleIds[index]);
        REQUIRE(stableCycleId.has_value());
        item.cycleId = *stableCycleId;
        item.stableKey = analysis.stableCycleIds[index];
        item.sourcePath = analysis.sourcePath;
        item.sourceStartSample = analysis.sourceStartSample + cycle.startSample;
        item.sourceEndSample = analysis.sourceStartSample + cycle.endSample;
        item.sampleRate = analysis.input.sampleRate();
        if (index < analysis.detection.featureMatrix.size())
        {
            const auto &feature = analysis.detection.featureMatrix[index];
            item.features.spectralCentroidHz = feature.spectralCentroidHz;
            item.features.f0Hz = feature.estimatedF0Hz;
            item.features.rms = feature.rms;
            item.features.spectralFlatness = feature.spectralFlatness;
            item.features.oddEvenRatio = feature.oddEvenRatio;
            item.features.spectralRolloffHz = feature.spectralRolloffHz;
            item.features.spectralBandwidthHz = feature.spectralBandwidthHz;
        }
        item.samples.assign(analysis.overview->samples()->begin() + cycle.startSample, analysis.overview->samples()->begin() + cycle.endSample);
        source.items.push_back(std::move(item));
    }
    return source;
}

}

TEST_CASE("Worker operation completion", "[workflow][operation-completion][log]")
{
    using ui::WorkerOperation;
    const auto root = ::wfcttl::tests::uniqueTempRoot("operation_completion");
    const auto sourcePath = root / "source.wav";
    const auto samples = ::wfcttl::tests::makeSine(kPeriodSamples, kSourceCycles);
    REQUIRE(::wfcttl::tests::writeWavSamples(sourcePath, product::core::constants::kDefaultSampleRate, samples));

    HeadlessWorkflow harness;
    auto &workflow = harness.workflow;
    workflow.importSources({sourcePath});
    auto selectionSettings = workflow.selectionSettings();
    selectionSettings.targetCount = kTargetCount;
    selectionSettings.similarityLimit = 1.0f;
    REQUIRE(workflow.setSelectionSettings(selectionSettings));

    const auto analyzeToken = harness.begin(WorkerOperation::Analyze);
    auto analyzed = harness.run<operations::AnalyzeOperation, operations::AnalyzeOperationResult>(
        WorkerOperation::Analyze, {.runToken = analyzeToken, .sourcePath = sourcePath,
                                   .analysisWindow = pipeline::AnalysisWindow{kPeriodSamples,
                                                                              static_cast<std::int64_t>(samples.size())},
                                   .settingsSnapshot = workflow.createSettingsSnapshot()});
    REQUIRE(analyzed.success);
    REQUIRE(workflow.runtimeState() == ui::RuntimeState::Running);
    REQUIRE_FALSE(workflow.hasDetectionResults());
    REQUIRE(harness.completion.apply(analyzeToken, sourcePath, std::move(analyzed)) ==
            operations::CompletionEffect::AnalysisUpdated);
    REQUIRE(workflow.hasDetectionResults());
    const auto originalCache = harness.worker.currentAnalysisCache();
    REQUIRE(originalCache);
    REQUIRE(originalCache->sourceStartSample == kPeriodSamples);

    auto candidates = workflow.getCycleCorrections();
    REQUIRE(candidates.size() > 2);
    const auto correctedId = candidates[1].cycleId;
    ++candidates[1].startSample;
    REQUIRE(workflow.editCycleBoundaries(correctedId, candidates[1].startSample, candidates[1].endSample));
    const auto expectedSpan = workflow.effectiveCycleSpan(correctedId);
    REQUIRE(expectedSpan == std::pair{candidates[1].startSample, candidates[1].endSample});
    const auto reextractToken = harness.begin(WorkerOperation::Reextract);
    auto reextracted = harness.run<operations::ReextractOperation, operations::ReextractOperationResult>(
        WorkerOperation::Reextract, {.runToken = reextractToken, .cache = *originalCache,
                                     .candidates = workflow.getCycleCorrections(),
                                     .settingsSnapshot = workflow.createSettingsSnapshot()});
    REQUIRE(reextracted.success);
    REQUIRE(harness.completion.apply(reextractToken, std::move(reextracted)) ==
            operations::CompletionEffect::AnalysisUpdated);
    REQUIRE(workflow.hasCycleCorrections());
    REQUIRE(workflow.effectiveCycleSpan(correctedId) == expectedSpan);
    const auto rebuiltCache = harness.worker.currentAnalysisCache();
    REQUIRE(rebuiltCache);
    REQUIRE(rebuiltCache != originalCache);
    REQUIRE(rebuiltCache->stableCycleIds == originalCache->stableCycleIds);

    const auto cycleSource = makeSourceSnapshot(*rebuiltCache);
    const auto preSelectionChain = workflow.chainCycleIds();
    auto selectionSource = cycleSource;
    selectionSource.items.erase(
        std::remove_if(selectionSource.items.begin(), selectionSource.items.end(),
                       [&preSelectionChain](const auto &item) {
                           const auto label = ui::WorkflowChainManager::makeCycleLabel(item.cycleId);
                           return std::find(preSelectionChain.begin(), preSelectionChain.end(), label) !=
                                  preSelectionChain.end();
                       }),
        selectionSource.items.end());
    REQUIRE(selectionSource.items.size() >= static_cast<size_t>(kTargetCount));
    for (auto &item : selectionSource.items)
    {
        item.featuresNeedRefresh = true;
        item.features.f0Hz = 0.0f;
        item.sampleRate = rebuiltCache->input.sampleRate();
    }
    auto selectionSnapshot = workflow.createSettingsSnapshot();
    selectionSnapshot.selection.similarityLimit = 1.0f;
    selectionSnapshot.selection.prefilterRules.f0RangeHz = std::pair{150.0f, 225.0f};
    const auto selectToken = harness.begin(WorkerOperation::AutoPick);
    auto selected = harness.run<operations::SelectionOperation, operations::SelectionOperationResult>(
        WorkerOperation::AutoPick, {.runToken = selectToken, .operation = WorkerOperation::AutoPick,
                                    .cycleSource = selectionSource, .targetCount = kTargetCount,
                                    .chainMultiplier = kChainCount, .requestedTotal = kTargetCount,
                                    .settingsSnapshot = selectionSnapshot});
    REQUIRE(selected.success);
    REQUIRE(selected.selectedCycleIds);
    std::vector<std::string> expectedChain;
    expectedChain.reserve(selected.selectedCycleIds->size());
    for (const auto cycleId : *selected.selectedCycleIds)
    {
        expectedChain.push_back(ui::WorkflowChainManager::makeCycleLabel(cycleId));
    }
    REQUIRE(expectedChain.size() == static_cast<size_t>(kTargetCount));
    REQUIRE(expectedChain != preSelectionChain);
    REQUIRE(harness.completion.apply(selectToken, WorkerOperation::AutoPick, std::move(selected)) ==
            operations::CompletionEffect::Applied);
    REQUIRE(workflow.chainCycleIds() == expectedChain);

    auto exportSource = cycleSource;
    for (auto &item : exportSource.items)
    {
        item.featuresNeedRefresh = true;
        item.features.f0Hz = 0.0f;
    }
    const auto exportToken = harness.begin(WorkerOperation::Export);
    const auto exportFolder = root / "exports";
    auto exported = harness.run<operations::ExportOperation, operations::ExportOperationResult>(
        WorkerOperation::Export, {.runToken = exportToken, .cycleSource = exportSource,
                                  .targetCount = kTargetCount, .frameLength = workflow.exportSettings().frameLength,
                                  .chainMultiplier = kChainCount, .chainLabels = workflow.chainCycleIds(),
                                  .exportFolder = exportFolder, .exportId = "exp_completion",
                                  .settingsSnapshot = workflow.createSettingsSnapshot()});
    REQUIRE(exported.success);
    REQUIRE(exported.exportedDir == exportFolder / "exp_completion");
    const auto firstExportCycleId = ui::WorkflowChainManager::parseCycleIdFromLabel(expectedChain.front());
    REQUIRE(firstExportCycleId);
    const auto exportedCycle = std::find_if(exportSource.items.begin(), exportSource.items.end(),
                                            [firstExportCycleId](const auto &item) {
                                                return item.cycleId == *firstExportCycleId;
                                            });
    REQUIRE(exportedCycle != exportSource.items.end());
    const auto manifestCycle =
        wfcttl::tests::readJsonFile(exported.exportedDir / "export.json")["chains"][0]["cycles"][0];
    CHECK(static_cast<int>(manifestCycle["cycle_id"]) == *firstExportCycleId);
    CHECK(manifestCycle["source_file"].toString().toStdString() == product::core::storage::pathToUtf8(sourcePath));
    CHECK(static_cast<juce::int64>(manifestCycle["source_start_sample"]) == exportedCycle->sourceStartSample);
    CHECK(static_cast<juce::int64>(manifestCycle["source_end_sample"]) == exportedCycle->sourceEndSample);
    CHECK_FALSE(std::filesystem::exists(root / "sessions"));
    workflow.requestCancel();
    harness.worker.requestWorkerCancel();
    REQUIRE(workflow.runtimeState() == ui::RuntimeState::Canceling);
    REQUIRE(harness.completion.apply(exportToken, exported) == operations::CompletionEffect::Applied);
    REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);

    const auto libraryFolder = root / "library";
    const auto groupIdResult = harness.session.ensureLibraryGroupId(libraryFolder);
    REQUIRE(groupIdResult);
    const auto groupId = groupIdResult.value();
    const auto saveCycles = [&](operations::CycleSourceSnapshot source) {
        const auto saveToken = harness.begin(WorkerOperation::SaveCycles);
        auto saved = harness.run<operations::SaveCyclesOperation, operations::SaveCyclesOperationResult>(
            WorkerOperation::SaveCycles,
            {.runToken = saveToken, .cycleSource = std::move(source), .libraryFolder = libraryFolder,
             .groupId = groupId, .sourceFile = sourcePath, .sampleRate = rebuiltCache->input.sampleRate(),
             .detection = workflow.createSettingsSnapshot().detection});
        REQUIRE(harness.completion.apply(saveToken, saved) == operations::CompletionEffect::Applied);
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        return saved;
    };

    const auto firstSave = saveCycles(exportSource);
    REQUIRE(firstSave.success);
    REQUIRE(firstSave.savedCount == static_cast<int>(exportSource.items.size()));
    REQUIRE(firstSave.unchangedCount == 0);
    for (const auto &row : firstSave.table.rows)
    {
        CHECK(row.f0Hz > 0.0f);
    }
    const auto correctedRow = std::find_if(firstSave.table.rows.begin(), firstSave.table.rows.end(),
                                           [&expectedSpan, rebuiltCache](const auto &row) {
                                               return row.sourceStartSample ==
                                                      rebuiltCache->sourceStartSample + expectedSpan->first;
                                           });
    CHECK(correctedRow != firstSave.table.rows.end());

    const auto repeatSave = saveCycles(exportSource);
    REQUIRE(repeatSave.success);
    REQUIRE(repeatSave.savedCount == 0);
    REQUIRE(repeatSave.unchangedCount == static_cast<int>(exportSource.items.size()));

    auto changed = exportSource;
    changed.items.resize(1);
    changed.items.front().sourceEndSample -= 1;
    changed.items.front().samples.pop_back();
    const auto changedSave = saveCycles(changed);
    REQUIRE(changedSave.success);
    REQUIRE(changedSave.savedCount == 1);
    const auto maxId = std::max_element(firstSave.table.rows.begin(), firstSave.table.rows.end(),
                                        [](const auto &lhs, const auto &rhs) { return lhs.id < rhs.id; })->id;
    REQUIRE(changedSave.table.rows.back().id == maxId + 1);

    const auto index = pipeline::LibraryIndexer{}.refresh(libraryFolder);
    REQUIRE(index);
    REQUIRE(index.value().entries.size() == exportSource.items.size() + 1U);
    REQUIRE(index.value().entries.front().groupId == groupId);

    const auto failureToken = harness.begin(WorkerOperation::Analyze);
    operations::AnalyzeOperationResult failure;
    failure.error = product::core::ErrorCode::NotEnoughCyclesAfterDetection;
    failure.errorDetail = "fixture error";
    REQUIRE(harness.completion.apply(failureToken, sourcePath, failure) == operations::CompletionEffect::AnalysisCleared);
    REQUIRE(workflow.lastErrorDetail() == failure.errorDetail);
    REQUIRE_FALSE(harness.worker.currentAnalysisCache());

    const auto cancelledToken = harness.begin(WorkerOperation::Analyze);
    const auto shouldCancel = harness.worker.workerCancellationCheck();
    REQUIRE_FALSE(shouldCancel());
    REQUIRE(harness.worker.publishWorkerProgress(cancelledToken, "current-run", 0.5f, "in progress", 1.0));
    const auto currentProgress = harness.worker.workerProgressLine();
    REQUIRE_FALSE(currentProgress.empty());
    REQUIRE(harness.completion.apply(failureToken, sourcePath, failure) == operations::CompletionEffect::Ignored);
    REQUIRE(workflow.runtimeState() == ui::RuntimeState::Running);
    REQUIRE(harness.worker.workerProgressLine() == currentProgress);

    workflow.requestCancel();
    harness.worker.requestWorkerCancel();
    REQUIRE(shouldCancel());
    REQUIRE(harness.completion.apply(cancelledToken, sourcePath, std::move(failure)) ==
            operations::CompletionEffect::Cancelled);
    REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
    REQUIRE_FALSE(workflow.lastError());
    REQUIRE_FALSE(harness.worker.currentAnalysisCache());

    std::function<bool()> latest;
    {
        ui::WorkerCoordinator worker;
        static_cast<void>(worker.beginWorkerRun());
        const auto superseded = worker.workerCancellationCheck();
        REQUIRE_FALSE(superseded());
        static_cast<void>(worker.beginWorkerRun());
        REQUIRE(superseded());
        latest = worker.workerCancellationCheck();
        REQUIRE_FALSE(latest());
    }
    REQUIRE(latest());

    const auto dataRoot = ::wfcttl::tests::uniqueTempRoot("operation_log");
    const ::wfcttl::tests::ScopedLogTarget logTarget(dataRoot);
    HeadlessWorkflow logHarness;

    const auto outcomeLines = [&]() {
        std::vector<std::string> outcomes;
        for (auto &line : ::wfcttl::tests::readLogLines(dataRoot))
        {
            if (line.find(" operation name=") != std::string::npos)
            {
                outcomes.push_back(std::move(line));
            }
        }
        return outcomes;
    };
    size_t loggedOutcomes = 0;
    const auto outcomeLine = [&]() {
        const auto outcomes = outcomeLines();
        REQUIRE(outcomes.size() == ++loggedOutcomes);
        return outcomes.back();
    };

    logHarness.workflow.importSources({sourcePath});
    const auto okToken = logHarness.begin(WorkerOperation::Analyze);
    auto loggedAnalysis = logHarness.run<operations::AnalyzeOperation, operations::AnalyzeOperationResult>(
        WorkerOperation::Analyze, {.runToken = okToken, .sourcePath = sourcePath,
                                   .settingsSnapshot = logHarness.workflow.createSettingsSnapshot()});
    REQUIRE(loggedAnalysis.success);
    REQUIRE(logHarness.completion.apply(okToken, sourcePath, std::move(loggedAnalysis)) ==
            operations::CompletionEffect::AnalysisUpdated);

    REQUIRE(std::regex_search(outcomeLine(), std::regex(R"( INFO operation name=analyze outcome=ok elapsed_ms=\d+$)")));

    const auto failedToken = logHarness.begin(WorkerOperation::Analyze);
    operations::AnalyzeOperationResult failed;
    failed.error = product::core::ErrorCode::FileNotFound;
    REQUIRE(logHarness.completion.apply(failedToken, dataRoot / "missing.wav", std::move(failed)) !=
            operations::CompletionEffect::Ignored);

    REQUIRE(std::regex_search(
        outcomeLine(),
        std::regex(R"( WARN operation name=analyze outcome=failed error=FILE_NOT_FOUND elapsed_ms=\d+$)")));

    const auto cancelledLogToken = logHarness.begin(WorkerOperation::Analyze);
    operations::AnalyzeOperationResult cancelled;
    cancelled.cancelled = true;
    REQUIRE(logHarness.completion.apply(cancelledLogToken, dataRoot / "source.wav", std::move(cancelled)) ==
            operations::CompletionEffect::Cancelled);

    REQUIRE(std::regex_search(outcomeLine(), std::regex(R"( INFO operation name=analyze outcome=cancelled elapsed_ms=\d+$)")));

    const auto staleToken = logHarness.begin(WorkerOperation::Analyze);
    static_cast<void>(logHarness.worker.beginWorkerRun());
    REQUIRE(logHarness.completion.apply(staleToken, dataRoot / "source.wav", operations::AnalyzeOperationResult{}) ==
            operations::CompletionEffect::Ignored);

    REQUIRE(outcomeLines().size() == loggedOutcomes);
}
