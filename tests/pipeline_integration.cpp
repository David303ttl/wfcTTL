// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "detection_corpus.h"
#include "test_utils.h"
#include "wav_test_utils.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <string>
#include <thread>
#include <tuple>
#include <vector>
#include <optional>

#include "app/session_manager.h"
#include "core/audio_buffer.h"
#include "core/app_version.h"
#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "io/audio_file_loader.h"
#include "io/report_writer.h"
#include "pipeline/command_utils.h"
#include "pipeline/library/library_writer.h"
#include "pipeline/library/indexer.h"
#include "pipeline/library_index.h"
#include "pipeline/commands/analyze_command.h"
#include "pipeline/commands/select_command.h"
#include "pipeline/orchestrator.h"
#include "pipeline/settings.h"

namespace core = david303ttl::wfcTTL::core;
namespace detection = david303ttl::wfcTTL::detection;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace io = david303ttl::wfcTTL::io;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace library = david303ttl::wfcTTL::pipeline::library;
namespace selection = david303ttl::wfcTTL::selection;

namespace {

constexpr int kCycleLength = 480;
constexpr int kFixtureTargetCount = 4;
constexpr int kFixtureNumBins = 4;
constexpr float kProgressTolerance = 1.0e-6f;
constexpr int kDetectionMinCycleLength = 400;
constexpr int kDetectionMaxCycleLength = 560;
constexpr int kFixtureCycleCount = 28;
constexpr int kCycleIdOffset = 1;
constexpr int kMultiChainUnderfillTargetCount = 8;
constexpr int kMultiChainUnderfillMultiplier = 2;
constexpr int kMultiChainUnderfillCycleInputCount = 12;
constexpr int kPipelineHappySeed = 1337;
constexpr int kPipelineCancelSeed = 99;
constexpr int kExpectedStageCount = 3;
constexpr int kMinPipelineProgressEvents = 4;
constexpr double kNonNegativeElapsedMs = 0.0;
constexpr float kExpectedCompletedProgress = 1.0f;
constexpr float kCycleInputAmplitude = 0.7f;
constexpr float kFeatureCentroidBase = 100.0f;
constexpr float kFeatureF0Base = 80.0f;
constexpr float kFeatureRms = 0.5f;
constexpr float kFeatureFlatness = 0.2f;
constexpr char kFixtureSourceFile[] = "fixture.wav";
constexpr char kStageAnalyze[] = "analyze";
constexpr char kStageSelect[] = "select";
constexpr char kStageExport[] = "export";
constexpr char kExportPipeCancelInExport[] = "exp_pipe_cancel_export";
constexpr char kExportPipeInvalid[] = "exp_pipe_invalid";
constexpr char kSessionPipeOk[] = "sess_pipe_ok";
constexpr char kExportPipeOk[] = "exp_pipe_ok";
constexpr char kSessionPipeCancel[] = "sess_pipe_cancel";
constexpr char kExportUnderfill[] = "exp_underfill";
constexpr float kCancelAfterSelectProgress = 0.7f;

using wfcttl::tests::uniqueTempRoot;

using wfcttl::tests::makeSine;

using wfcttl::tests::makeMonoBuffer;

selection::Config makeSelectionConfig()
{
    selection::Config config;
    config.strategy = selection::Strategy::MaxMin;
    config.targetCount = kFixtureTargetCount;
    config.numBins = kFixtureNumBins;
    config.balanceBy = selection::BalanceAxis::SpectralCentroid;
    return config;
}

exporting::PackagingConfig makePackagingConfig(const std::filesystem::path &root, const std::string &exportId)
{
    exporting::PackagingConfig config;
    config.outputRoot = root;
    config.exportId = exportId;
    config.targetCount = kFixtureTargetCount;
    config.chainMultiplier = core::constants::kDefaultChainMultiplier;
    config.frameLength = core::constants::kDigitaktFrameLenC3;
    return config;
}

pipeline::PipelineConfig makePipelineConfig(const std::filesystem::path &packagingRoot, const std::string &exportId,
                                            const int runSeed = kPipelineHappySeed)
{
    pipeline::PipelineConfig config;
    config.detectionMode = detection::Mode::Analysis;
    config.detectionConfig.minCycleLength = kDetectionMinCycleLength;
    config.detectionConfig.maxCycleLength = kDetectionMaxCycleLength;
    config.selectionConfig = makeSelectionConfig();
    config.packagingConfig = makePackagingConfig(packagingRoot, exportId);
    config.sourceFile = kFixtureSourceFile;
    config.runSeed = static_cast<uint64_t>(runSeed);
    return config;
}

std::vector<exporting::CycleInput> makeCycleInputs(const int count)
{
    std::vector<exporting::CycleInput> cycles;
    cycles.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        exporting::CycleInput cycle;
        cycle.cycleId = i + kCycleIdOffset;
        cycle.sourceStartSample = i * kCycleLength;
        cycle.sourceEndSample = cycle.sourceStartSample + kCycleLength;
        cycle.sourceFile = kFixtureSourceFile;
        cycle.samples = makeSine(kCycleLength, kCycleIdOffset, kCycleInputAmplitude);
        cycle.features.spectralCentroidHz = kFeatureCentroidBase + static_cast<float>(i);
        cycle.features.f0Hz = kFeatureF0Base + static_cast<float>(i);
        cycle.features.rms = kFeatureRms;
        cycle.features.spectralFlatness = kFeatureFlatness;
        cycles.push_back(std::move(cycle));
    }
    return cycles;
}

template <typename CycleContainer>
auto runPackager(exporting::Packager &packager, const CycleContainer &cycles,
                 const exporting::PackagingConfig &config)
{
    pipeline::CancellationToken cancelToken;
    return packager.run(cycles, config, cancelToken);
}

}

TEST_CASE("Pipeline stage commands", "[pipeline][analyze][cancellation][select][validate][packager]")
{
    const auto input = makeMonoBuffer(makeSine(kCycleLength, kFixtureCycleCount));
    const auto analyzeContext = [&input](const std::optional<pipeline::AnalysisWindow> window) {
        pipeline::CommandContext context;
        context.input = input;
        context.sourcePath = kFixtureSourceFile;
        context.detectionMode = detection::Mode::Analysis;
        context.detectionConfig.minCycleLength = kDetectionMinCycleLength;
        context.detectionConfig.maxCycleLength = kDetectionMaxCycleLength;
        context.analysisWindow = window;
        return context;
    };
    pipeline::AnalyzeCommand analyze;
    pipeline::SelectCommand select;
    pipeline::CancellationToken cancelled;
    cancelled.cancel();

    auto fullContext = analyzeContext(std::nullopt);
    REQUIRE(analyze.validate(fullContext).isValid);
    REQUIRE(analyze.execute(fullContext));
    REQUIRE(fullContext.monoBuffer.size() == static_cast<size_t>(input.numFrames()));

    auto boundedContext = analyzeContext(pipeline::AnalysisWindow{0, kCycleLength * 27});
    const auto boundedResult = analyze.execute(boundedContext);
    REQUIRE(boundedContext.monoBuffer.size() == static_cast<size_t>(kCycleLength * 27));
    if (!boundedResult)
    {
        REQUIRE(boundedResult.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection);
    }

    auto invalidContext = analyzeContext(pipeline::AnalysisWindow{42, 42});
    const auto invalidValidation = analyze.validate(invalidContext);
    REQUIRE_FALSE(invalidValidation.isValid);
    REQUIRE(invalidValidation.fieldErrors.contains("analysisWindow"));
    const auto invalidResult = analyze.execute(invalidContext);
    REQUIRE_FALSE(invalidResult);
    REQUIRE(invalidResult.error().code == core::ErrorCode::InvalidAudio);

    auto cancelledContext = analyzeContext(std::nullopt);
    cancelledContext.cancelToken = &cancelled;
    const auto cancelledAnalyze = analyze.execute(cancelledContext);
    REQUIRE_FALSE(cancelledAnalyze);
    REQUIRE(cancelledAnalyze.error().code == core::ErrorCode::OperationCancelled);
    CHECK(cancelledContext.monoBuffer.empty());
    CHECK_FALSE(cancelledContext.detectionResult.has_value());

    pipeline::CommandContext emptyContext;
    REQUIRE_FALSE(analyze.validate(emptyContext).isValid);
    REQUIRE(select.validate(emptyContext).isValid);
    emptyContext.selectionConfig.similarityLimit = -0.5f;
    REQUIRE_FALSE(select.validate(emptyContext).isValid);

    detection::DetectionResult featureOnly;
    featureOnly.featureMatrix.resize(16);
    int cancelChecks = 0;
    const auto candidates =
        pipeline::makeSelectionCandidates(featureOnly, {}, [&cancelChecks]() { return ++cancelChecks > 3; });
    REQUIRE_FALSE(candidates);
    REQUIRE(candidates.error().code == core::ErrorCode::OperationCancelled);
    CHECK(cancelChecks == 4);

    pipeline::CommandContext selectContext;
    selectContext.monoBuffer = makeSine(kCycleLength, 8);
    selectContext.detectionResult.emplace();
    for (int index = 0; index < 8; ++index)
    {
        const auto start = index * kCycleLength;
        selectContext.detectionResult->cycles.push_back(
            detection::Cycle{index, start, start + kCycleLength, kCycleLength, 0.9f, 0.5f, 100.0f, 0.5f});
        selectContext.detectionResult->featureMatrix.push_back(
            detection::FeatureVector{static_cast<float>(kCycleLength), 0.5f, 0.9f, 100.0f + static_cast<float>(index),
                                     0.2f, 2000.0f, 100.0f, 0.5f});
    }
    selectContext.selectionConfig = makeSelectionConfig();
    selectContext.selectionConfig.targetCount = 1;
    selectContext.cancelToken = &cancelled;
    const auto cancelledSelect = select.execute(selectContext);
    REQUIRE_FALSE(cancelledSelect);
    REQUIRE(cancelledSelect.error().code == core::ErrorCode::OperationCancelled);

    auto underfill = makePackagingConfig(uniqueTempRoot("packager_underfill"), kExportUnderfill);
    underfill.targetCount = kMultiChainUnderfillTargetCount;
    underfill.chainMultiplier = kMultiChainUnderfillMultiplier;
    exporting::Packager packager;
    const auto packaged = runPackager(packager, makeCycleInputs(kMultiChainUnderfillCycleInputCount), underfill);
    REQUIRE_FALSE(packaged);
    REQUIRE(packaged.error().code == core::ErrorCode::UnderfilledSelectionExportBlocked);
}

TEST_CASE("Pipeline orchestrator", "[pipeline][integration][cancel][determinism][errors]")
{
    pipeline::PipelineOrchestrator orchestrator;
    const auto sineInput = makeMonoBuffer(makeSine(kCycleLength, kFixtureCycleCount));
    const auto root = uniqueTempRoot("pipeline_orchestrator");

    std::vector<pipeline::PipelineProgress> progressEvents;
    auto config = makePipelineConfig(root, kExportPipeOk);
    config.sessionId = kSessionPipeOk;
    const auto first = orchestrator.run({sineInput, config}, [&progressEvents](const pipeline::PipelineProgress &progress) {
        progressEvents.push_back(progress);
    });
    INFO("pipeline error: " << (first ? std::string("ok") : std::string(core::toString(first.error().code))));
    REQUIRE(first);
    REQUIRE(first.value().terminalState == pipeline::TerminalState::Completed);
    REQUIRE(first.value().workerThreadId != std::this_thread::get_id());
    REQUIRE(first.value().stageSequence == std::vector<std::string>{"analyze", "select", "export"});
    REQUIRE(first.value().stageTimings.size() == static_cast<size_t>(kExpectedStageCount));
    for (const auto &timing : first.value().stageTimings)
    {
        REQUIRE(timing.elapsedMs >= kNonNegativeElapsedMs);
    }
    REQUIRE(first.value().determinismVerified);
    REQUIRE(std::filesystem::exists(first.value().packageResult.exportJsonPath));
    REQUIRE(first.value().packageResult.exportDir == root / kExportPipeOk);
    const auto exportJson = wfcttl::tests::readTextFile(first.value().packageResult.exportJsonPath);
    REQUIRE(exportJson.find("\"source_file\": \"" + std::string(kFixtureSourceFile) + "\"") != std::string::npos);
    REQUIRE(exportJson.find("\"library_key\"") == std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(root / "sessions"));
    REQUIRE(progressEvents.size() >= static_cast<size_t>(kMinPipelineProgressEvents));
    float lastProgress = 0.0f;
    for (const auto &event : progressEvents)
    {
        REQUIRE_FALSE(event.runId.empty());
        REQUIRE(event.sessionId == kSessionPipeOk);
        REQUIRE(event.exportId == kExportPipeOk);
        REQUIRE(event.stageElapsedMs >= kNonNegativeElapsedMs);
        REQUIRE(event.normalizedProgress + kProgressTolerance >= lastProgress);
        lastProgress = event.normalizedProgress;
    }
    REQUIRE(lastProgress == Approx(kExpectedCompletedProgress));

    const auto repeat = orchestrator.run({sineInput, makePipelineConfig(root, "")});
    REQUIRE(repeat);
    REQUIRE(repeat.value().terminalState == first.value().terminalState);
    REQUIRE(repeat.value().determinismVerified);
    REQUIRE(repeat.value().stageSequence == first.value().stageSequence);
    REQUIRE(repeat.value().selectionResult.selectedIndices == first.value().selectionResult.selectedIndices);
    REQUIRE(repeat.value().sessionId.rfind("sess_", 0) == 0);
    REQUIRE(repeat.value().exportId.rfind("exp_", 0) == 0);

    auto cancelInSelect = makePipelineConfig(root, "exp_pipe_cancel_verify", kPipelineCancelSeed);
    cancelInSelect.sessionId = kSessionPipeCancel;
    cancelInSelect.deterministicMode = true;
    bool cancelledAtSelectionCompletion = false;
    const auto selectCancelled = orchestrator.run(
        {sineInput, cancelInSelect},
        [&orchestrator, &cancelledAtSelectionCompletion](const pipeline::PipelineProgress &progress) {
            if (progress.stageName == kStageSelect && progress.normalizedProgress >= kCancelAfterSelectProgress &&
                !progress.errorCode.has_value())
            {
                cancelledAtSelectionCompletion = true;
                orchestrator.cancel();
            }
        });
    REQUIRE(cancelledAtSelectionCompletion);
    REQUIRE(selectCancelled);
    REQUIRE(selectCancelled.value().terminalState == pipeline::TerminalState::Cancelled);
    REQUIRE(selectCancelled.value().stageSequence == std::vector<std::string>{kStageAnalyze, kStageSelect});
    REQUIRE_FALSE(selectCancelled.value().failureStage.has_value());
    REQUIRE_FALSE(selectCancelled.value().failureCode.has_value());
    REQUIRE_FALSE(selectCancelled.value().determinismVerified);
    REQUIRE_FALSE(std::filesystem::exists(root / "exp_pipe_cancel_verify"));

    bool exportStarted = false;
    const auto exportCancelled = orchestrator.run(
        {sineInput, makePipelineConfig(root, kExportPipeCancelInExport, kPipelineCancelSeed)},
        [&orchestrator, &exportStarted](const pipeline::PipelineProgress &progress) {
            if (progress.stageName == kStageExport && !progress.errorCode.has_value())
            {
                exportStarted = true;
                orchestrator.cancel();
            }
        });
    REQUIRE(exportStarted);
    REQUIRE(exportCancelled);
    REQUIRE(exportCancelled.value().terminalState == pipeline::TerminalState::Cancelled);
    REQUIRE_FALSE(std::filesystem::exists(root / kExportPipeCancelInExport));
    REQUIRE_FALSE(std::filesystem::exists(root / ".wfc_staging" / kExportPipeCancelInExport));

    using ConfigEdit = void (*)(pipeline::PipelineConfig &);
    const std::tuple<ConfigEdit, std::optional<std::string>> invalidSettings[] = {
        {[](pipeline::PipelineConfig &edited) { edited.selectionConfig.similarityLimit = 2.0f; }, kStageSelect},
        {[](pipeline::PipelineConfig &edited) { edited.packagingConfig.frameLength = 1; }, kStageExport},
        {[](pipeline::PipelineConfig &edited) { edited.packagingConfig.outputRoot.clear(); }, std::nullopt}};
    for (const auto &[edit, failingStage] : invalidSettings)
    {
        auto invalid = makePipelineConfig(root, kExportPipeInvalid);
        edit(invalid);
        std::vector<pipeline::PipelineProgress> events;
        const auto rejected = orchestrator.run(
            {sineInput, invalid}, [&events](const pipeline::PipelineProgress &progress) { events.push_back(progress); });
        REQUIRE_FALSE(rejected);
        REQUIRE(rejected.error().code == core::ErrorCode::InvalidArgument);
        REQUIRE(events.size() == 1);
        REQUIRE(events.front().errorCode == core::ErrorCode::InvalidArgument);
        if (failingStage)
        {
            REQUIRE(events.front().stageName == *failingStage);
        }
    }
    REQUIRE_FALSE(std::filesystem::exists(root / kExportPipeInvalid));

    const auto silent = orchestrator.run(
        {makeMonoBuffer(std::vector<float>(kCycleLength * kFixtureCycleCount, 0.0f)), makePipelineConfig(root, "exp_errors")});
    REQUIRE_FALSE(silent);
    REQUIRE((silent.error().code == core::ErrorCode::InputTooSilent ||
             silent.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection));
}

TEST_CASE("Pipeline scenarios", "[pipeline][integration][scenario][unicode]")
{
    SECTION("Assisted scenario imports and exports a working region from the synthetic corpus")
    {
        namespace corpus = david303ttl::wfcTTL::tests::corpus;
        constexpr float kWavQuantizationTolerance = 2.0f / 32768.0f;
        const auto leadingAudio = makeSine(kCycleLength, kFixtureCycleCount);
        io::AudioFileLoader loader;
        pipeline::PipelineOrchestrator orchestrator;

        constexpr std::array<std::string_view, 3> kScenarioSignals{"sine_437_gap", "sine_33_5", "white_noise"};
        for (const auto &signal : corpus::buildDetectionCorpus())
        {
            if (std::find(kScenarioSignals.begin(), kScenarioSignals.end(), signal.name) == kScenarioSignals.end())
            {
                continue;
            }
            CAPTURE(signal.name);
            const auto root = uniqueTempRoot("assisted_corpus");
            const auto sourcePath = root / (signal.name + ".wav");
            auto sourceSamples = leadingAudio;
            const auto regionSamples = signal.buffer.samples();
            sourceSamples.insert(sourceSamples.end(), regionSamples.begin(), regionSamples.end());
            REQUIRE(wfcttl::tests::writeWavSamples(sourcePath, signal.buffer.sampleRate(), sourceSamples));

            const io::DecodeWindow workingRegion{
                static_cast<int64_t>(leadingAudio.size()),
                static_cast<double>(signal.buffer.numFrames()) / signal.buffer.sampleRate()};
            const auto decoded = loader.load(sourcePath, workingRegion);
            REQUIRE(decoded);
            REQUIRE(decoded.value().sampleRate() == signal.buffer.sampleRate());
            REQUIRE(decoded.value().numChannels() == signal.buffer.numChannels());
            REQUIRE(decoded.value().numFrames() == signal.buffer.numFrames());
            REQUIRE(std::equal(regionSamples.begin(), regionSamples.end(), decoded.value().samples().begin(),
                               [](const float expected, const float actual) {
                                   return std::abs(expected - actual) <= kWavQuantizationTolerance;
                               }));

            const auto outputRoot = root / "output";
            pipeline::PipelineConfig config;
            config.selectionConfig = makeSelectionConfig();
            config.selectionConfig.strategy = selection::Strategy::ThresholdUnique;
            config.selectionConfig.similarityLimit = 1.0f;
            config.packagingConfig = makePackagingConfig(outputRoot, "exp_corpus");
            config.packagingConfig.writeTargetLengthCycles = true;
            config.sourceFile = sourcePath;
            config.runSeed = kPipelineHappySeed;

            const auto result = orchestrator.run({decoded.value(), config});
            if (!signal.isPeriodic || signal.voicedStretches.front().startPeriodSamples < config.detectionConfig.minCycleLength)
            {
                REQUIRE_FALSE(result);
                REQUIRE(result.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection);
                REQUIRE_FALSE(std::filesystem::exists(outputRoot));
                continue;
            }

            REQUIRE(result);
            const auto &report = result.value();
            REQUIRE(report.terminalState == pipeline::TerminalState::Completed);
            REQUIRE(report.determinismVerified);
            REQUIRE(std::filesystem::exists(report.packageResult.exportJsonPath));

            const auto &selected = report.selectionResult.selectedIndices;
            const auto &cycles = report.detectionResult.cycles;
            REQUIRE(selected.size() == static_cast<size_t>(kFixtureTargetCount));
            REQUIRE(report.packageResult.targetLengthCycleFiles.size() == selected.size());
            for (size_t index = 0; index < selected.size(); ++index)
            {
                const auto &cycle = cycles.at(static_cast<size_t>(selected[index]));
                REQUIRE(cycle.startSample >= 0);
                REQUIRE(cycle.endSample <= decoded.value().numFrames());
                REQUIRE(cycle.lengthSamples >= config.detectionConfig.minCycleLength);
                REQUIRE(cycle.lengthSamples <= config.detectionConfig.maxCycleLength);
                const auto exported =
                    loader.load(report.packageResult.targetLengthCycleFiles[index], io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
                REQUIRE(exported);
                REQUIRE(exported.value().numFrames() == config.packagingConfig.frameLength);
            }
            REQUIRE(report.packageResult.chainFiles.size() == 1);
            const auto chain = loader.load(report.packageResult.chainFiles.front(), io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
            REQUIRE(chain);
            REQUIRE(chain.value().numFrames() == kFixtureTargetCount * config.packagingConfig.frameLength);
        }
    }

    SECTION("Pipeline, settings, session, library index and export round-trip under a non-ASCII root")
    {
        const auto verifyRoundTrip = [](const std::filesystem::path &root) {
            pipeline::PipelineOrchestrator orchestrator;
            auto config = makePipelineConfig(root / L"exports", "exp_unicode_rt");
            config.packagingConfig.writeTargetLengthCycles = true;
            const auto sourceFile = root / L"\u017ar\u00f3d\u0142o.wav";
            config.sourceFile = sourceFile;

            const auto result = orchestrator.run({makeMonoBuffer(makeSine(kCycleLength, kFixtureCycleCount)), config});
            REQUIRE(result);
            REQUIRE(result.value().terminalState == pipeline::TerminalState::Completed);
            REQUIRE(std::filesystem::exists(result.value().packageResult.exportJsonPath));
            REQUIRE_FALSE(result.value().packageResult.targetLengthCycleFiles.empty());
            REQUIRE(std::filesystem::exists(result.value().packageResult.targetLengthCycleFiles.front()));
            const auto manifest = wfcttl::tests::readJsonFile(result.value().packageResult.exportJsonPath);
            const auto firstCycle = manifest["chains"][0]["cycles"][0];
            REQUIRE(firstCycle["source_file"].toString().toStdString() == core::storage::pathToUtf8(sourceFile));

            const auto libraryRoot = root / L"biblioteka_\u65e5\u672c";
            library::SaveCyclesRequest request;
            request.libraryRoot = libraryRoot;
            const auto groupId = library::makeGroupId(libraryRoot);
            REQUIRE(groupId);
            request.groupId = groupId.value();
            request.sourceFile = core::storage::pathToUtf8(sourceFile);
            request.sampleRate = core::constants::kDefaultSampleRate;
            auto cycle = makeCycleInputs(1).front();
            request.cycles.push_back({cycle.cycleId, cycle.sourceStartSample, cycle.sourceEndSample, 1.0f, 1.0f, 1.0f,
                                      cycle.samples});
            pipeline::CancellationToken token;
            REQUIRE(library::saveCycles(request, token));
            const auto refreshed = pipeline::LibraryIndexer{}.refresh(libraryRoot);
            REQUIRE(refreshed);
            REQUIRE(refreshed.value().entries.size() == 1U);
            REQUIRE(core::storage::pathFromUtf8(refreshed.value().entries.front().sourceFile) == sourceFile);
            REQUIRE(std::filesystem::exists(refreshed.value().entries.front().wavPath));

            const auto settingsPath = root / "settings.json";
            pipeline::SettingsData settings;
            settings.libraryFolder = libraryRoot;
            pipeline::SettingsStore store;
            REQUIRE(store.save(settingsPath, settings));
            const auto reloadedSettings = store.load(settingsPath);
            REQUIRE(reloadedSettings);
            REQUIRE((reloadedSettings.value().settings.libraryFolder == libraryRoot.lexically_normal()));

            david303ttl::wfcTTL::app::SessionManager session;
            REQUIRE(session.beginRecoveryTracking(root));
            david303ttl::wfcTTL::app::RecoverySnapshot snapshot;
            snapshot.activeSource = root / "source.wav";
            snapshot.currentTab = "Import";
            REQUIRE(session.persistRecoverySnapshot(snapshot));

            david303ttl::wfcTTL::app::SessionManager recoveredSession;
            REQUIRE(recoveredSession.beginRecoveryTracking(root));
            REQUIRE(recoveredSession.hasUncleanShutdown());
            REQUIRE(recoveredSession.latestRecoverySnapshot().has_value());
            REQUIRE(recoveredSession.latestRecoverySnapshot()->activeSource == snapshot.activeSource);
        };

        verifyRoundTrip(wfcttl::tests::uniqueNonAsciiTempRoot("pipeline"));
    }
}

