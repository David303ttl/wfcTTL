// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "main-panel.h"
#include "main-panel_ui_ids.h"
#include "ui/ui_constants.h"
#include "core/diagnostic_log.h"
#include "ui/helpers/data_helpers.h"
#include "ui/helpers/frame_view_helpers.h"
#include "ui/helpers/session_recovery_manager.h"
#include "ui/helpers/label_formatter.h"
#include "ui/helpers/view_state_manager.h"
#include "ui/helpers/runtime_settings_persistence.h"
#include "pipeline/library/library_writer.h"
#include "pipeline/settings/settings_path_utils.h"
#include "ui/operations/worker_operation_factory.h"
#include "ui/operations/operation_completion.h"
#include "ui/operations/workflow_message_callback.h"
#include "ui/operations/analyze_operation.h"
#include "ui/operations/reextract_operation.h"
#include "ui/operations/selection_operation.h"
#include "ui/operations/export_operation.h"
#include "ui/operations/save_cycles_operation.h"
#include "ui/tabs/detect/detect_controller.h"
#include "ui/tabs/detect/detect_view.h"
#include "ui/tabs/import/import_controller.h"
#include "ui/tabs/import/import_view.h"
#include "ui/tabs/library/library_controller.h"
#include "ui/tabs/library/library_view.h"
#include "ui/tabs/export/export_controller.h"
#include "core/storage_utils.h"
#include "ui/helpers/path_helpers.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <thread>
#include <utility>

#include "core/constants.h"
#include "io/audio_file_loader.h"
#include "pipeline/progress_messages.h"
#include "pipeline/stage_constants.h"

namespace david303ttl::wfcTTL::ui {

namespace progress_messages = ::david303ttl::wfcTTL::pipeline::progress_messages;

namespace {
constexpr int kNoSamples = 0;
constexpr size_t kActivityNotesLimit = 10;

[[nodiscard]] juce::String tooltipWithin(juce::Component *start, const juce::Component *root)
{
    if (root == nullptr || start == nullptr || !root->isParentOf(start))
        return {};
    for (auto *component = start; component != nullptr && component != root; component = component->getParentComponent())
    {
        if (auto *client = dynamic_cast<juce::SettableTooltipClient *>(component))
        {
            if (auto tooltip = client->getTooltip(); tooltip.isNotEmpty())
                return tooltip;
        }
    }
    return {};
}

[[nodiscard]] helpers::ViewUpdateContext makeViewUpdateContext(MainPanel &panel)
{
    return helpers::ViewUpdateContext{
        &panel.workflowModel(),
        &panel.detectView().detectFrameView(),
        &panel.libraryView().frameView(),
        &panel.exportView().frameView(),
        panel.detectBoundaryEditModeEnabledState(),
        panel.detectBoundarySnapToZeroCrossingEnabledState(),
    };
}

}

operations::WorkerProgressCallback MainPanel::workerProgressCallback()
{
    return [safeThis = juce::Component::SafePointer<MainPanel>(this)](
               const uint64_t runToken, std::string stage, const float progress, std::string_view message,
               const double elapsedMs) {
        juce::MessageManager::callAsync([safeThis, runToken, stage = std::move(stage), progress,
                                         message = std::string(message), elapsedMs]() mutable {
            if (auto *panel = safeThis.getComponent())
            {
                panel->publishWorkerProgress(runToken, std::move(stage), progress, message, elapsedMs);
            }
        });
    };
}

bool MainPanel::beginWorkerOperation(const WorkerOperation operation)
{
    if (operation != WorkerOperation::Analyze || workflow.preview().active)
    {
        stopPreviewPlayback();
    }
    if (workflow.beginOperation(operation))
    {
        return true;
    }
    refreshView();
    return false;
}

void MainPanel::failWorkerOperationStart(const WorkerOperation operation)
{
    workerCoordinator_->clearWorkerProgress();
    workflow.completeOperation(operation, false, core::ErrorCode::InternalRuntimeError);
    refreshView();
}

void MainPanel::startWorkerOperation(std::shared_ptr<operations::IOperation> operation, const uint64_t runToken,
                                     std::string stage, const float progress, const std::string_view message)
{
    workerCoordinator_->setActiveOperation(operation);
    publishWorkerProgress(runToken, std::move(stage), progress, message, 0.0);
    operation->start();
}

operations::OperationCompletion MainPanel::operationCompletion()
{
    return operations::OperationCompletion(workflow, *workerCoordinator_, sessionManager);
}

void MainPanel::runAnalyzeOperation(const bool reuseDetection)
{
    if (!beginWorkerOperation(WorkerOperation::Analyze))
    {
        return;
    }

    const auto sourcePath = workflow.activeSource();
    const auto analysisWindow = currentAnalysisWindow();
    const auto analysisSampleRate = importWaveformRequestedSampleRate;
    const auto settingsSnapshot = workflow.createSettingsSnapshot();
    const auto runToken = workerCoordinator_->beginWorkerRun();

    auto analyzeOp = std::dynamic_pointer_cast<operations::AnalyzeOperation>(
        workerCoordinator_->operationFactory().create(WorkerOperation::Analyze));
    if (!analyzeOp)
    {
        failWorkerOperationStart(WorkerOperation::Analyze);
        return;
    }
    analyzeOp->setContext(operations::AnalyzeOperation::Context{
        .runToken = runToken,
        .sourcePath = sourcePath,
        .analysisWindow = analysisWindow,
        .processingSampleRate = analysisSampleRate,
        .settingsSnapshot = settingsSnapshot,
        .cachedDetection = reuseDetection ? currentAnalysisCache() : nullptr,
        .externalCancelRequested = workerCoordinator_->workerCancellationCheck(),
        .onProgress = workerProgressCallback(),
        .onComplete = operations::makeWorkflowMessageCallback(
            *this, [runToken, sourcePath](MainPanel &panel, operations::AnalyzeOperationResult result) {
                const auto effect = panel.operationCompletion().apply(runToken, sourcePath, std::move(result));
                if (effect == operations::CompletionEffect::AnalysisUpdated)
                {
                    panel.updateFrameViewsFromAnalysis(*panel.currentAnalysisCache());
                    panel.focusedCycleOrigin = FocusedCycleOrigin::AnalyzeList;
                    panel.focusedLibraryStableKey.clear();
                    panel.refreshDetectScopeFromFocus();
                }
                else if (effect == operations::CompletionEffect::AnalysisCleared)
                {
                    panel.clearFrameViews();
                }
                if (effect != operations::CompletionEffect::Ignored)
                {
                    panel.refreshView();
                }
            })
    });

    if (!analyzeOp->canExecute(settingsSnapshot, &workflow))
    {
        failWorkerOperationStart(WorkerOperation::Analyze);
        return;
    }

    startWorkerOperation(std::move(analyzeOp), runToken, pipeline::kStageAnalyze, core::constants::kProgressMin,
                         progress_messages::text(progress_messages::MessageKey::DecodeStarted));
}

bool MainPanel::canReextract() const
{
    const auto cache = currentAnalysisCache();
    const auto &ids = workflow.availableCycleIds();
    if (cache == nullptr || ids.empty())
    {
        return false;
    }
    const auto &indices = workerCoordinator_->visibleCycleIndices();
    if (indices.size() != ids.size())
    {
        return true;
    }

    for (size_t index = 0; index < ids.size(); ++index)
    {
        const auto span = workflow.effectiveCycleSpan(ids[index]);
        const auto sourceIndex = indices[index];
        if (sourceIndex >= cache->stableCycleIds.size() || cache->stableCycleIds[sourceIndex] != ids[index])
        {
            return true;
        }
        const auto &cycle = cache->detection.cycles[sourceIndex];
        if (!span || span->first != cycle.startSample || span->second != cycle.endSample)
        {
            return true;
        }
    }
    return false;
}

void MainPanel::runReextractOperation()
{
    const auto cache = currentAnalysisCache();
    if (cache == nullptr || !canReextract())
    {
        refreshView();
        return;
    }
    if (!beginWorkerOperation(WorkerOperation::Reextract))
    {
        return;
    }

    auto reextractOp = std::dynamic_pointer_cast<operations::ReextractOperation>(
        workerCoordinator_->operationFactory().create(WorkerOperation::Reextract));
    if (!reextractOp)
    {
        failWorkerOperationStart(WorkerOperation::Reextract);
        return;
    }

    const auto settingsSnapshot = workflow.createSettingsSnapshot();
    const auto runToken = workerCoordinator_->beginWorkerRun();
    reextractOp->setContext(operations::ReextractOperation::Context{
        .runToken = runToken,
        .cache = *cache,
        .candidates = workflow.getCycleCorrections(),
        .settingsSnapshot = settingsSnapshot,
        .externalCancelRequested = workerCoordinator_->workerCancellationCheck(),
        .onComplete = operations::makeWorkflowMessageCallback(
            *this, [runToken](MainPanel &panel, operations::ReextractOperationResult result) {
                const auto effect = panel.operationCompletion().apply(runToken, std::move(result));
                if (effect != operations::CompletionEffect::Ignored)
                {
                    panel.refreshView();
                }
            })
    });

    if (!reextractOp->canExecute(settingsSnapshot, &workflow))
    {
        failWorkerOperationStart(WorkerOperation::Reextract);
        return;
    }

    startWorkerOperation(std::move(reextractOp), runToken, pipeline::kStageAnalyze,
                         core::constants::kPipelineProgressAnalyzeStartWeight, "Reextract started");
}

void MainPanel::runSelectionOperation(const WorkerOperation operation)
{
    if (operation != WorkerOperation::AutoPick && operation != WorkerOperation::Repick &&
        operation != WorkerOperation::GenerateChainSet)
    {
        return;
    }
    if (!beginWorkerOperation(operation))
    {
        return;
    }

    auto selectionOp = std::dynamic_pointer_cast<operations::SelectionOperation>(
        workerCoordinator_->operationFactory().create(operation));
    if (!selectionOp)
    {
        failWorkerOperationStart(operation);
        return;
    }

    const auto cycleSource = buildCycleSourceSnapshot().value_or(operations::CycleSourceSnapshot{});
    auto settingsSnapshot = workflow.createSettingsSnapshot();
    const auto targetCount = settingsSnapshot.selection.targetCount;
    const auto isChainSet = operation == WorkerOperation::GenerateChainSet;
    settingsSnapshot.selection.unbounded = settingsSnapshot.selection.unbounded && isChainSet;
    const auto unbounded = settingsSnapshot.selection.unbounded;
    const auto chainMultiplier = unbounded ? settingsSnapshot.selection.chainLimit
                                           : (isChainSet ? workflow.effectiveChainMultiplier()
                                                         : core::constants::kDefaultChainMultiplier);
    const auto requestedTotal = unbounded ? targetCount : targetCount * chainMultiplier;

    const auto runToken = workerCoordinator_->beginWorkerRun();

    selectionOp->setContext(operations::SelectionOperation::Context{
        .runToken = runToken,
        .operation = operation,
        .cycleSource = cycleSource,
        .targetCount = targetCount,
        .chainMultiplier = chainMultiplier,
        .requestedTotal = requestedTotal,
        .settingsSnapshot = settingsSnapshot,
        .externalCancelRequested = workerCoordinator_->workerCancellationCheck(),
        .onProgress = workerProgressCallback(),
        .onComplete = operations::makeWorkflowMessageCallback(
            *this, [runToken, operation](MainPanel &panel, operations::SelectionOperationResult result) {
                if (panel.operationCompletion().apply(runToken, operation, std::move(result)) !=
                    operations::CompletionEffect::Ignored)
                {
                    panel.refreshView();
                }
            })
    });

    if (!selectionOp->canExecute(settingsSnapshot, &workflow))
    {
        failWorkerOperationStart(operation);
        return;
    }

    startWorkerOperation(std::move(selectionOp), runToken, pipeline::kStageSelect,
                         core::constants::kPipelineProgressAnalyzeWeight, "Selection started");
}

void MainPanel::runExportOperation()
{
    if (exportFolder().empty())
    {
        chooseFolder("Choose the export folder", {}, [this](const std::filesystem::path &folder) {
            if (setExportFolder(folder))
            {
                runExportOperation();
            }
        });
        return;
    }
    if (!beginWorkerOperation(WorkerOperation::Export))
    {
        return;
    }

    auto exportOp = std::dynamic_pointer_cast<operations::ExportOperation>(
        workerCoordinator_->operationFactory().create(WorkerOperation::Export));
    if (!exportOp)
    {
        failWorkerOperationStart(WorkerOperation::Export);
        return;
    }

    const auto cycleSource = buildCycleSourceSnapshot().value_or(operations::CycleSourceSnapshot{});
    auto settingsSnapshot = workflow.createSettingsSnapshot();
    const auto targetCount = settingsSnapshot.selection.targetCount;
    const auto frameLength = settingsSnapshot.export_.frameLength;
    const auto chainLabels = workflow.chainCycleIds();
    const auto chainMultiplier = workflow.effectiveChainMultiplier();
    const auto runToken = workerCoordinator_->beginWorkerRun();
    const auto workingRegion = cycleSource.items.empty()
                                   ? std::optional<WorkingRegionSnapshot>{}
                                   : std::optional(workflow.workingRegionSnapshot(
                                         importView_->importFrameView().sampleRate()));
    exportOp->setContext(operations::ExportOperation::Context{
        .runToken = runToken,
        .cycleSource = cycleSource,
        .libraryCycles = helpers::DataHelpers::libraryCyclesForChain(*this),
        .targetCount = targetCount,
        .frameLength = frameLength,
        .chainMultiplier = chainMultiplier,
        .chainLabels = chainLabels,
        .exportFolder = exportFolder(),
        .exportId = exportIdGenerator_.nextExportId(),
        .workingRegion = workingRegion,
        .settingsSnapshot = settingsSnapshot,
        .externalCancelRequested = workerCoordinator_->workerCancellationCheck(),
        .onProgress = workerProgressCallback(),
        .onComplete = operations::makeWorkflowMessageCallback(
            *this, [runToken](MainPanel &panel, operations::ExportOperationResult result) {
                const auto effect = panel.operationCompletion().apply(runToken, result);
                if (effect == operations::CompletionEffect::Applied)
                {
                    if (result.success)
                    {
                        panel.lastSuccessfulExportDir = std::move(result.exportedDir);
                    }
                    else if (!result.errorDetail.empty())
                    {
                        panel.pushActivityNote("Export failed: " + result.errorDetail);
                    }
                    if (result.partialSuccess && !result.partialSummary.empty())
                    {
                        panel.pushActivityNote("Export partial-success summary:\n" + result.partialSummary);
                    }
                }
                if (effect != operations::CompletionEffect::Ignored)
                {
                    panel.refreshView();
                }
            })
    });

    if (!exportOp->canExecute(settingsSnapshot, &workflow))
    {
        failWorkerOperationStart(WorkerOperation::Export);
        return;
    }

    startWorkerOperation(std::move(exportOp), runToken, pipeline::kStageExport,
                         core::constants::kPipelineProgressAnalyzeWeight + core::constants::kPipelineProgressSelectWeight,
                         "Export started");
}

void MainPanel::runSaveCyclesOperation(const bool saveView)
{
    const auto cache = currentAnalysisCache();
    if (!saveView && cache == nullptr)
    {
        refreshView();
        return;
    }
    if (libraryFolder().empty())
    {
        chooseFolder("Choose the library folder", {}, [this](const std::filesystem::path &folder) {
            if (setLibraryFolder(folder))
            {
                runSaveCyclesOperation();
            }
        });
        return;
    }

    if (!beginWorkerOperation(WorkerOperation::SaveCycles))
    {
        return;
    }

    auto saveOp = std::dynamic_pointer_cast<operations::SaveCyclesOperation>(
        workerCoordinator_->operationFactory().create(WorkerOperation::SaveCycles));
    if (!saveOp)
    {
        failWorkerOperationStart(WorkerOperation::SaveCycles);
        return;
    }

    const auto runToken = workerCoordinator_->beginWorkerRun();
    const auto folder = libraryFolder();
    const auto collectionName = libraryView_->collectionName.getText().trim().toStdString();
    const auto groupIdResult = saveView || !collectionName.empty()
                                   ? pipeline::library::makeGroupId(folder)
                                   : sessionManager.ensureLibraryGroupId(folder);
    if (!groupIdResult)
    {
        failWorkerOperationStart(WorkerOperation::SaveCycles);
        pushActivityNote(std::string("Could not allocate a library group ID: ") + groupIdResult.error().message);
        return;
    }
    const auto groupId = groupIdResult.value();
    std::vector<pipeline::LibraryIndexEntry> entries;
    if (saveView)
    {
        for (const auto &key : libraryCycleStableKeys)
        {
            const auto *entry = pipeline::findLibraryEntry(libraryIndex, key);
            if (!entry)
            {
                failWorkerOperationStart(WorkerOperation::SaveCycles);
                return;
            }
            entries.push_back(*entry);
        }
    }
    const auto settingsSnapshot = workflow.createSettingsSnapshot();
    saveOp->setContext(operations::SaveCyclesOperation::Context{
        .runToken = runToken,
        .cycleSource = saveView ? operations::CycleSourceSnapshot{} : buildCycleSourceSnapshot().value_or(operations::CycleSourceSnapshot{}),
        .libraryFolder = folder,
        .groupId = groupId,
        .collectionName = collectionName,
        .entries = std::move(entries),
        .sourceFile = cache ? cache->sourcePath : std::filesystem::path{},
        .sampleRate = cache ? cache->input.sampleRate() : 0,
        .detection = settingsSnapshot.detection,
        .externalCancelRequested = workerCoordinator_->workerCancellationCheck(),
        .onProgress = workerProgressCallback(),
        .onComplete = operations::makeWorkflowMessageCallback(
            *this, [runToken, folder, groupId](MainPanel &panel, operations::SaveCyclesOperationResult result) {
                const auto effect = panel.operationCompletion().apply(runToken, result);
                if (effect == operations::CompletionEffect::Applied)
                {
                    if (result.success && panel.hasLibraryIndex && panel.libraryIndex.root == folder)
                    {
                        pipeline::applyCycleTable(panel.libraryIndex, groupId, result.table);
                        panel.libraryController_->showSavedCollection(groupId);
                    }
                    if (result.success)
                    {
                        panel.pushActivityNote(
                            "Saved " + std::to_string(result.savedCount) + " cycles to library group " + groupId +
                            "; " + std::to_string(result.unchangedCount) + " were already stored.");
                    }
                    else if (!result.errorDetail.empty())
                    {
                        panel.pushActivityNote("Save Cycles failed: " + result.errorDetail);
                    }
                }
                if (effect != operations::CompletionEffect::Ignored)
                {
                    panel.refreshView();
                }
            })
    });

    if (!saveOp->canExecute(settingsSnapshot, &workflow))
    {
        failWorkerOperationStart(WorkerOperation::SaveCycles);
        return;
    }

    startWorkerOperation(std::move(saveOp), runToken, pipeline::kStageSave, core::constants::kProgressMin,
                         "Save Cycles started");
}

WorkerCoordinator::AnalysisCachePtr MainPanel::currentAnalysisCache() const
{
    return workerCoordinator_->currentAnalysisCache();
}

std::optional<MainPanel::CycleSourceSnapshot> MainPanel::buildCycleSourceSnapshot()
{
    return helpers::DataHelpers::buildCycleSourceSnapshot(*this);
}

void MainPanel::clearAnalysisCache()
{
    workerCoordinator_->clearAnalysisCache();
    detectBoundaryEditModeEnabled = false;
    focusedCycleOrigin = FocusedCycleOrigin::Unknown;
    lastDetectScopeCycleId = constants::kInvalidFocusedCycleId;
    lastDetectScopeSourcePath.clear();
    lastLibraryScopeCycleId = constants::kInvalidFocusedCycleId;
    lastLibraryScopeSourcePath.clear();
}

int MainPanel::processingSampleRate() const noexcept
{
    return core::constants::resolveProcessingSampleRate(workflow.preview().deviceSampleRate);
}

bool MainPanel::reloadSourceForProcessingRate()
{
    if (workflow.activeSource().empty() || importWaveformRequestedSampleRate == processingSampleRate() ||
        !workflow.reloadActiveSource())
    {
        return false;
    }
    core::diagnostics::write(core::diagnostics::Level::Info, "import",
                             "processing rate " + std::to_string(processingSampleRate()) + " Hz; source reloaded");
    clearAnalysisCache();
    clearFrameViews();
    requestImportWaveformLoad();
    refreshView();
    return true;
}

void MainPanel::clearFrameViews()
{
    helpers::FrameViewHelpers::clearFrameViews(*this);
}

void MainPanel::requestImportWaveformLoad()
{
    const auto sourcePath = workflow.activeSource();
    const auto sampleRate = processingSampleRate();
    importWaveformRequestedSourcePath = sourcePath;
    importWaveformRequestedSampleRate = sampleRate;
    ++importWaveformLoadToken;
    const auto loadToken = importWaveformLoadToken;
    importView_->importFrameView().clear();
    if (sourcePath.empty())
    {
        workflow.resetAnalysisRegion();
        return;
    }

    juce::Component::SafePointer<MainPanel> safeThis(this);
    std::thread([safeThis, loadToken, sourcePath, sampleRate]() {
        io::AudioFileLoader loader;
        auto decoded = loader.load(sourcePath, io::DecodePolicy::importFullFile(sampleRate));
        const auto reportFailure = [safeThis, loadToken](const core::Error &error) {
            juce::MessageManager::callAsync([safeThis, loadToken, error]() {
                if (safeThis == nullptr || safeThis->importWaveformLoadToken != loadToken)
                {
                    return;
                }
                safeThis->workflow.reportSourceLoadFailure(error);
                safeThis->refreshView();
            });
        };
        if (!decoded)
        {
            reportFailure(decoded.error());
            return;
        }

        auto mono = decoded.value().getMono();
        if (!mono)
        {
            reportFailure(mono.error());
            return;
        }

        auto sampleSnapshot = std::make_shared<const std::vector<float>>(std::move(mono.value()));
        auto overview = std::make_shared<const MinMaxPyramid>(std::move(sampleSnapshot));

        juce::MessageManager::callAsync(
            [safeThis, loadToken, sourcePath, sampleRate, overview = std::move(overview)]() mutable {
                if (safeThis == nullptr)
                {
                    return;
                }
                if (safeThis->importWaveformLoadToken != loadToken ||
                    safeThis->importWaveformRequestedSourcePath != sourcePath)
                {
                    return;
                }

                safeThis->importView_->importFrameView().setOverviewSummary(std::move(overview));
                safeThis->importView_->importFrameView().setSampleRate(static_cast<float>(sampleRate));
                const auto sampleCount = safeThis->importView_->importFrameView().sampleCount();
                safeThis->workflow.restoreCurrentFileState(sampleRate, sampleCount);
                auto region = safeThis->workflow.analysisRegion();
                if (region.endSample <= region.startSample || region.endSample > sampleCount)
                {
                    region.startSample = kNoSamples;
                    region.endSample = sampleCount;
                }
                static_cast<void>(safeThis->workflow.setAnalysisRegion(region, sampleCount));
                safeThis->syncImportRegionToFrameView();
                safeThis->importController_->restorePresetLock();
                safeThis->refreshView();
            });
    }).detach();
}

void MainPanel::syncImportRegionToFrameView()
{
    const auto sampleCount = importView_->importFrameView().sampleCount();
    if (sampleCount <= kNoSamples)
    {
        importView_->importFrameView().clearRegionSelection();
        return;
    }

    static_cast<void>(workflow.setAnalysisRegion(workflow.analysisRegion(), sampleCount));
    const auto region = workflow.analysisRegion();
    importView_->importFrameView().setRegionSelection({region.startSample, region.endSample, region.enabled});
}

std::optional<pipeline::AnalysisWindow> MainPanel::currentAnalysisWindow() const
{
    const auto region = workflow.analysisRegion();
    if (!region.enabled || region.endSample <= region.startSample)
    {
        return std::nullopt;
    }
    return pipeline::AnalysisWindow{region.startSample, region.endSample};
}

void MainPanel::updateFrameViewsFromAnalysis(const AnalysisCache &cache)
{
    auto context = makeViewUpdateContext(*this);
    helpers::ViewStateManager::updateFromAnalysis(context, cache);
}

void MainPanel::refreshExportFrameViewFromChain()
{
    helpers::FrameViewHelpers::refreshExportChainView(*this);
}

void MainPanel::refreshDetectScopeFromFocus()
{
    helpers::FrameViewHelpers::refreshDetectScopeFromFocus(*this);
}

void MainPanel::refreshLibraryScopeFromFocus()
{
    helpers::FrameViewHelpers::refreshLibraryScopeFromFocus(*this);
}

void MainPanel::saveCurrentViewport()
{
    auto context = makeViewUpdateContext(*this);
    helpers::ViewStateManager::saveCurrentViewport(context);
}

void MainPanel::restoreCurrentViewport()
{
    auto context = makeViewUpdateContext(*this);
    helpers::ViewStateManager::restoreCurrentViewport(context);
}

void MainPanel::timerCallback()
{
    maybePersistSessionRecoverySnapshot(false);
    updateDetectAdvancedHelperText();
}

void MainPanel::maybePersistSessionRecoverySnapshot(const bool force)
{
    helpers::SessionRecoveryContext context;
    context.buildSnapshot = [this]() -> app::RecoverySnapshot {
        app::RecoverySnapshot snapshot;
        snapshot.activeSource = workflow.activeSource();
        snapshot.workingRegion = workflow.workingRegionSnapshot(importView_->importFrameView().sampleRate());
        snapshot.targetFrameCount = workflow.selectionSettings().targetCount;
        snapshot.frameLength = workflow.exportSettings().frameLength;
        snapshot.currentTab = helpers::LabelFormatter::workflowTabLabel(workflow.currentTab());
        snapshot.chainRefs = workflow.chainCycleIds();
        return snapshot;
    };
    context.persistSnapshot = [this](const app::RecoverySnapshot &snapshot) {
        return sessionManager.persistRecoverySnapshot(snapshot);
    };
    context.lastPersistAt = &lastSessionRecoverySnapshotAt;
    helpers::SessionRecoveryManager::maybePersistSessionRecoverySnapshot(context, force);
}

void MainPanel::updateDetectAdvancedHelperText()
{
    const auto detectAdvancedVisible = workflow.currentTab() == WorkflowTab::DetectAnalyze &&
                                       workflow.getCurrentTier(ProductTab::DetectAnalyze) == SettingsTier::Advanced;

    juce::String nextText = detectAdvancedHelperDefaultText;
    if (detectAdvancedVisible)
    {
        const auto *root = detectView_->advancedSettingsContent();
        auto tooltip =
            tooltipWithin(juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(), root);
        if (tooltip.isEmpty())
            tooltip = tooltipWithin(juce::Component::getCurrentlyFocusedComponent(), root);
        if (tooltip.isNotEmpty())
            nextText = tooltip;
    }

    if (nextText == lastDetectAdvancedHelperText)
    {
        return;
    }

    lastDetectAdvancedHelperText = nextText;
    detectView_->detectAdvancedTierHint().setText(lastDetectAdvancedHelperText, juce::dontSendNotification);
}

std::optional<int> MainPanel::parseCycleId(const std::string &label)
{
    return helpers::DataHelpers::parseCycleId(label);
}

std::optional<MainPanel::CycleDisplayFeatures> MainPanel::resolveCycleDisplayFeatures(const int cycleId) const
{
    const auto features = helpers::DataHelpers::resolveCycleDisplayFeatures(*this, cycleId);
    if (!features.has_value())
    {
        return std::nullopt;
    }
    return CycleDisplayFeatures{features->cycleId, features->centroidHz, features->f0Hz, features->rms};
}

std::string MainPanel::formatCycleDisplayLabel(const CycleDisplayFeatures &features) const
{
    return helpers::DataHelpers::formatCycleDisplayLabel(
        helpers::CycleDisplayFeatures{features.cycleId, features.centroidHz, features.f0Hz, features.rms});
}

std::unordered_map<std::string, ChainCycleSortFeatures> MainPanel::buildChainSortFeatureMap() const
{
    return helpers::DataHelpers::buildChainSortFeatureMap(*this);
}

bool MainPanel::setLibraryFolder(const std::filesystem::path &folder)
{
    const auto sanitized = pipeline::settings::sanitizeFolderPath(folder);
    if (sanitized.empty())
    {
        pushActivityNote("Library folder not changed: " + core::storage::pathToUtf8(folder) +
                                    " is not an absolute folder path.");
        refreshView();
        return false;
    }
    libraryFolderSetting_ = sanitized;
    persistUserSettings(true);
    refreshLibraryIndexData();
    refreshView();
    return true;
}

void MainPanel::chooseFolder(const juce::String &title, const std::filesystem::path &current,
                             std::function<void(const std::filesystem::path &)> onChosen)
{
    folderChooser = std::make_unique<juce::FileChooser>(title, helpers::juceFileFromPath(current));
    constexpr auto chooserFlags =
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    folderChooser->launchAsync(chooserFlags, [this, onChosen = std::move(onChosen)](const juce::FileChooser &chooser) {
        const auto chosen = chooser.getResult();
        auto callback = onChosen;
        folderChooser.reset();
        if (chosen != juce::File{} && callback)
        {
            callback(helpers::pathFromJuceFile(chosen));
        }
    });
}

bool MainPanel::setExportFolder(const std::filesystem::path &folder)
{
    const auto sanitized = pipeline::settings::sanitizeFolderPath(folder);
    if (sanitized.empty())
    {
        pushActivityNote("Export folder not changed: " + core::storage::pathToUtf8(folder) +
                                    " is not an absolute folder path.");
        refreshView();
        return false;
    }
    exportFolderSetting_ = sanitized;
    persistUserSettings(true);
    refreshView();
    return true;
}

void MainPanel::loadUserSettings()
{
    helpers::RuntimeSettingsPersistence::loadUserSettings(*this);
}

void MainPanel::persistUserSettings(const bool force)
{
    helpers::RuntimeSettingsPersistence::persistUserSettings(*this, force);
}

void MainPanel::refreshLibraryIndexData()
{
    if (libraryController_)
        libraryController_->resetCollections();
    if (libraryFolder().empty())
    {
        hasLibraryIndex = false;
        libraryIndex = pipeline::LibraryIndex{};
        focusedLibraryStableKey.clear();
        return;
    }
    applyLibraryIndexResult(pipeline::LibraryIndexer{}.refresh(libraryFolder()));
}

void MainPanel::applyLibraryIndexResult(core::Result<pipeline::LibraryIndex> refreshed)
{
    lastLibraryLoadedCycleId = constants::kInvalidFocusedCycleId;
    lastLibraryLoadedCyclePath.clear();
    lastLibraryLoadedSamples.reset();
    if (!refreshed)
    {
        hasLibraryIndex = false;
        libraryIndex = pipeline::LibraryIndex{};
        focusedLibraryStableKey.clear();
        libraryView_->statusLabel().setText(
            "Library scan failed for " + core::storage::pathToUtf8(libraryFolder()) + ": " + refreshed.error().message,
            juce::dontSendNotification);
        return;
    }

    libraryIndex = std::move(refreshed.value());
    hasLibraryIndex = true;
    if (!focusedLibraryStableKey.empty() && pipeline::findLibraryEntry(libraryIndex, focusedLibraryStableKey) == nullptr)
    {
        focusedLibraryStableKey.clear();
    }
}

void MainPanel::requestWorkerCancel()
{
    workerCoordinator_->requestWorkerCancel();
}

void MainPanel::publishWorkerProgress(const uint64_t runToken, std::string stage, const float normalizedProgress,
                                      std::string_view message, const double elapsedMs)
{
    if (workerCoordinator_->publishWorkerProgress(runToken, std::move(stage), normalizedProgress, message, elapsedMs))
    {
        refreshWorkerProgressStatus();
    }
}

std::string MainPanel::workerProgressLine() const
{
    return workerCoordinator_->workerProgressLine();
}

void MainPanel::pushActivityNote(std::string message)
{
    if (message.empty())
    {
        return;
    }

    activityNotes.push_back(std::move(message));
    if (activityNotes.size() > kActivityNotesLimit)
    {
        activityNotes.erase(
            activityNotes.begin(),
            activityNotes.begin() + static_cast<std::ptrdiff_t>(
                activityNotes.size() - kActivityNotesLimit));
    }
}

void MainPanel::handleFocusedCycleSelection(const int cycleId)
{
    if (cycleId <= kNoSamples)
    {
        return;
    }

    const auto focusChanged = workflow.focusedCycleId() != cycleId;
    if (focusChanged)
    {
        workflow.setFocusedCycleId(cycleId);
    }

    refreshDetectScopeFromFocus();
    refreshLibraryScopeFromFocus();

    if (focusChanged)
    {
        refreshFocusedPreview();
    }
}

bool MainPanel::resolveFocusedLibraryCycleSamples(std::vector<float> &samples, int &sampleRate,
                                                  std::filesystem::path &sourcePath)
{
    return helpers::DataHelpers::resolveFocusedLibraryCycleSamples(*this, samples, sampleRate, sourcePath);
}

bool MainPanel::saveLibraryCycleMetadata(const std::string &key, std::string displayName,
                                         std::vector<std::string> tags)
{
    if (!hasLibraryIndex)
    {
        return false;
    }
    const auto *entry = pipeline::findLibraryEntry(libraryIndex, key);
    if (entry == nullptr)
    {
        return false;
    }
    const auto groupId = entry->groupId;
    const auto cycleId = entry->cycleId;
    auto updated = pipeline::library::updateCycleMetadata(libraryIndex.root, groupId,
                                                          pipeline::cycleTableForGroup(libraryIndex, groupId), cycleId,
                                                          std::move(displayName), std::move(tags));
    if (!updated)
    {
        pushActivityNote(std::string("Saving library metadata failed: ") + updated.error().message);
        return false;
    }
    pipeline::applyCycleTable(libraryIndex, groupId, updated.value());
    return true;
}

bool MainPanel::renameLibraryCycles(const std::vector<std::string> &keys, const std::string &prefix)
{
    if (!hasLibraryIndex || keys.empty() || prefix.empty())
        return false;
    std::map<std::string, std::vector<std::pair<int, std::string>>> groups;
    for (size_t i = 0; i < keys.size(); ++i)
    {
        const auto *entry = pipeline::findLibraryEntry(libraryIndex, keys[i]);
        if (entry == nullptr)
            return false;
        groups[entry->groupId].emplace_back(entry->cycleId, prefix + " " + std::to_string(i + 1));
    }
    for (const auto &[group, names] : groups)
    {
        auto updated = pipeline::library::renameCycles(libraryIndex.root, group,
                                                        pipeline::cycleTableForGroup(libraryIndex, group), names);
        if (!updated)
        {
            pushActivityNote(std::string("Bulk rename stopped; earlier groups may have been saved: ") +
                                        updated.error().message);
            return false;
        }
        pipeline::applyCycleTable(libraryIndex, group, updated.value());
    }
    return true;
}

int MainPanel::selectedChainIndex() const
{
    return libraryView_->chainList().getSelectedRow();
}

}
