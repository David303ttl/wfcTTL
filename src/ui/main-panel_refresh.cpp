// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "main-panel.h"
#include "main-panel_ui_ids.h"
#include "ui/ui_constants.h"
#include "ui/helpers/label_formatter.h"
#include "ui/helpers/path_helpers.h"
#include "ui/tabs/detect/detect_controller.h"
#include "ui/tabs/detect/detect_model.h"
#include "ui/tabs/library/library_controller.h"
#include "ui/tabs/export/export_controller.h"
#include "ui/tabs/settings/settings_controller.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/app_version.h"
#include "core/constants.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::ui {
namespace {
constexpr int kHertzPerKilohertz = 1000;
constexpr int kNoSamples = 0;
constexpr int kSecondsDisplayPrecision = 3;
constexpr float kNoSampleRateHz = 0.0f;
constexpr size_t kMinSwappableChainSize = 2U;
constexpr char kUnavailableMetricText[] = "--";
constexpr int kNoDiagnosticsChars = 0;
constexpr char kDirtyStatusSuffix[] = " [Chain Dirty]";
constexpr char kLibraryChainLabelClean[] = "Export Chain (your selected order)";
constexpr char kLibraryChainLabelDirty[] = "Export Chain (your selected order) *dirty";
constexpr char kLastExportPrefix[] = "Last export: ";
constexpr char kExportFolderPrefix[] = "Export folder: ";
constexpr char kExportFolderNotChosen[] = "Export folder: not chosen; Export asks for one.";
}

void MainPanel::refreshView()
{
    if (refreshViewInProgress)
    {
        return;
    }
    const juce::ScopedValueSetter<bool> refreshGuard(refreshViewInProgress, true);

    syncListRows();
    refreshImportStatusAndRegion();

    refreshStatusAndTabsFromModel();

    refreshPreviewAndSettingsValues();

    refreshTierVisibilityAndHints();

    refreshControlEnablement();

    refreshDiagnosticsPanel();

    refreshListModelsIfNeeded();

    syncLibrarySelectionFromWorkflow();

    refreshChildControllers();
}

void MainPanel::refreshWorkerProgressStatus()
{
    detailStatus.setText(statusDetailWithProgress(), juce::dontSendNotification);
    refreshDiagnosticsPanel();
}

std::string MainPanel::statusDetailWithProgress() const
{
    auto detailLine = workflow.status().detailLine;
    if (const auto progressLine = workerProgressLine(); !progressLine.empty())
    {
        detailLine += " | " + progressLine;
    }
    return detailLine;
}

void MainPanel::refreshImportStatusAndRegion()
{
    const auto &status = workflow.status();
    std::ostringstream importGuidance;
    importGuidance << status.importGuidance;
    const auto queuedCount = workflow.queuedSources().size();
    importGuidance << " Queue items: " << queuedCount << '.';
    importView_->setStatus(importGuidance.str());

    const auto activeSourcePath = workflow.activeSource();
    if (activeSourcePath != importWaveformRequestedSourcePath)
    {
        requestImportWaveformLoad();
    }
    const auto activeFileName =
        activeSourcePath.empty() ? std::string("none") : core::storage::pathToUtf8(activeSourcePath.filename());
    std::ostringstream activeInfo;
    activeInfo << "Active source: " << activeFileName;
    if (!activeSourcePath.empty())
    {
        activeInfo << " | Path: " << core::storage::pathToUtf8(activeSourcePath);
    }
    importView_->setSourceInfo(activeInfo.str());
    syncImportRegionToFrameView();
    const auto analysisRegion = workflow.analysisRegion();
    importView_->setUseRegionToggleState(analysisRegion.enabled);
    std::ostringstream regionInfo;
    const auto importSampleCount = importView_->importFrameView().sampleCount();
    if (importSampleCount <= kNoSamples)
    {
        regionInfo << kUnavailableMetricText;
    }
    else
    {
        const auto durationSamples = std::max(kNoSamples, analysisRegion.endSample - analysisRegion.startSample);
        const auto sampleRate = importView_->importFrameView().sampleRate();
        regionInfo << "Region: " << analysisRegion.startSample << " .. " << analysisRegion.endSample
                   << " (" << durationSamples << " samples)";
        if (sampleRate > kNoSampleRateHz)
        {
            const auto durationSeconds = static_cast<double>(durationSamples) / static_cast<double>(sampleRate);
            regionInfo << " | " << std::fixed << std::setprecision(kSecondsDisplayPrecision) << durationSeconds << " s";
        }
    }
    importView_->setRegionInfo(regionInfo.str());
}

void MainPanel::refreshStatusAndTabsFromModel()
{
    const auto rate = processingSampleRate();
    const auto rateKhz = juce::String(rate / static_cast<double>(kHertzPerKilohertz),
                                      rate % kHertzPerKilohertz == 0 ? 0 : 1) + " kHz";
    const auto &outputBox = settingsView().outputDeviceBox();
    const auto outputName =
        outputBox.getSelectedId() != 0 ? outputBox.getText() : outputBox.getTextWhenNothingSelected();
    deviceChipButton.setButtonText(outputName + "  |  " + rateKhz);

    const auto &status = workflow.status();
    detectView_->setStatus(status.detectGuidance, workflow.lastError().has_value());

    const auto cache = currentAnalysisCache();
    if (cache != nullptr && detectView_->detectFrameView().getWidth() > kNoSamples &&
        detectView_->detectFrameView().sampleCount() == kNoSamples)
    {
        updateFrameViewsFromAnalysis(*cache);
        refreshDetectScopeFromFocus();
        refreshLibraryScopeFromFocus();
    }
    if (cache != nullptr &&
        (cache->sourcePath != lastDetectScopeSourcePath || workflow.focusedCycleId() != lastDetectScopeCycleId))
    {
        refreshDetectScopeFromFocus();
    }
    if (cache != nullptr &&
        (cache->sourcePath != lastLibraryScopeSourcePath || workflow.focusedCycleId() != lastLibraryScopeCycleId))
    {
        refreshLibraryScopeFromFocus();
    }
    refreshExportFrameViewFromChain();
    auto &libraryStatus = libraryView_->statusLabel();
    const auto folder = core::storage::pathToUtf8(libraryFolder());
    const auto warning = hasLibraryIndex && !libraryIndex.warnings.empty();
    const auto hint = folder.empty() ? std::string("Choose a library folder in Settings or save a detection.") : folder;
    libraryStatus.setText(warning ? libraryIndex.warnings.front() : hint, juce::dontSendNotification);
    libraryStatus.setTooltip(warning ? hint + "\n" + libraryIndex.warnings.front() : hint);
    const auto chainDirty = workflow.chainDirty();
    exportView_->statusLabel().setText(chainDirty ? status.exportGuidance + kDirtyStatusSuffix : status.exportGuidance,
                                       juce::dontSendNotification);
    libraryView_->libraryChainListLabel().setText(chainDirty ? kLibraryChainLabelDirty : kLibraryChainLabelClean,
                                                  juce::dontSendNotification);
    if (!lastSuccessfulExportDir.empty())
    {
        exportView_->exportPathInfoLabel().setText(juce::String(kLastExportPrefix) + helpers::displayText(lastSuccessfulExportDir),
                                                   juce::dontSendNotification);
    }
    else
    {
        exportView_->exportPathInfoLabel().setText(
            exportFolder().empty() ? juce::String(kExportFolderNotChosen)
                                   : juce::String(kExportFolderPrefix) + helpers::displayText(exportFolder()),
            juce::dontSendNotification);
    }
    globalStatus.setText(status.statusLine, juce::dontSendNotification);
    detailStatus.setText(statusDetailWithProgress(), juce::dontSendNotification);

    updateTabAvailability();
    applyTabSelectionFromModel();
}

void MainPanel::refreshPreviewAndSettingsValues()
{
    workflow.setPreviewUnderruns(previewCoordinator_->underrunCount());
    const auto previewState = workflow.preview();
    detectView_->previewGainSlider().setValue(previewState.gainDb, juce::dontSendNotification);
    detectView_->previewMuteToggle().setToggleState(previewState.muted, juce::dontSendNotification);
    detectView_->previewButton().setButtonText(previewState.active ? "Stop Preview" : "Preview");
    libraryView_->previewButton().setButtonText(previewState.active ? "Stop Preview" : "Preview");
    exportView_->previewButton().setButtonText(previewState.active ? "Stop Preview" : "Preview");
    const auto exportPolicy = workflow.exportSettings();
    const auto resampler = exportPolicy.resamplerPolicy == exporting::ResamplerPolicy::HighQualityBandlimited
                               ? "HQ bandlimited" : "linear";
    const auto dither = exportPolicy.ditherMode == exporting::DitherMode::Tpdf ? "TPDF" : "none";
    exportView_->previewPolicyLabel().setText(
        "Preview: " + juce::String(exportPolicy.frameLength) + " samples, " + juce::String(exportPolicy.sampleRate) +
            " Hz, " + resampler + ", " + juce::String(core::constants::kNormalizationPeakTargetDbfs, 1) +
            " dBFS; export " + juce::String(core::constants::kExportBitDepth) + "-bit, dither " + dither +
            ". Preview omits export quantization and dither; device conversion can differ.",
        juce::dontSendNotification);
    exportView_->previewPolicyLabel().setTooltip(exportView_->previewPolicyLabel().getText());
    const auto &devices = previewCoordinator_->outputDevices();
    settingsView().setOutputDeviceList(
        devices, PreviewCoordinator::itemForDevice(devices, previewState.preferredDeviceId));

    const auto selectionSettings = workflow.selectionSettings();
    const auto exportSettings = workflow.exportSettings();
    exportView_->targetFrameBox().setSelectedId(selectionSettings.targetCount, juce::dontSendNotification);
    libraryView_->targetFrameBox().setSelectedId(selectionSettings.targetCount, juce::dontSendNotification);
    exportView_->sampleRateBox().setSelectedId(exportSettings.sampleRate, juce::dontSendNotification);
    exportView_->setFrameLengthOptions(exportSettings.sampleRate);
    exportView_->frameLengthBox().setSelectedId(exportSettings.frameLength, juce::dontSendNotification);
    const auto selectedMultiplier = workflow.effectiveChainMultiplier();
    exportView_->setChainPlan(selectedMultiplier, selectionSettings.targetCount,
                              static_cast<int>(workflow.chainCycleIds().size()));
    exportView_->resamplerPolicyBox().setSelectedId(panel_ids::resamplerPolicyToItemId(exportSettings.resamplerPolicy),
                                                    juce::dontSendNotification);
    exportView_->ditherModeBox().setSelectedId(panel_ids::ditherModeToItemId(exportSettings.ditherMode),
                                               juce::dontSendNotification);
    exportView_->numBinsBox().setSelectedId(selectionSettings.numBins, juce::dontSendNotification);
}

void MainPanel::refreshTierVisibilityAndHints()
{
    const auto detectTier = workflow.getCurrentTier(ProductTab::DetectAnalyze);
    const auto exportTier = workflow.getCurrentTier(ProductTab::ChainExport);
    const auto detectBasicVisible = detectTier == SettingsTier::Basic;
    const auto exportBasicVisible = exportTier == SettingsTier::Basic;
    const auto detectAdvancedVisible = !detectBasicVisible;
    const auto thresholdUniqueSelected = workflow.selectionSettings().strategy == selection::Strategy::ThresholdUnique;
    detectView_->detectTierBasicButton().setToggleState(detectBasicVisible, juce::dontSendNotification);
    detectView_->detectTierAdvancedButton().setToggleState(!detectBasicVisible, juce::dontSendNotification);
    exportView_->tierBasicButton().setToggleState(exportBasicVisible, juce::dontSendNotification);
    exportView_->tierAdvancedButton().setToggleState(!exportBasicVisible, juce::dontSendNotification);
    for (int section = 0; section < detect::kDetectSectionCount; ++section)
        detectView_->setSectionExpanded(section, detectModel_->isSectionExpanded(section));

    const auto showBasicSimilarityLimit = detectBasicVisible && thresholdUniqueSelected;

    detectView_->detectMinCycleLengthSlider().setVisible(true);
    detectView_->detectMaxCycleLengthSlider().setVisible(true);
    detectView_->detectCycleToleranceSlider().setVisible(true);
    detectView_->selectionStrategyBox().setVisible(true);
    detectView_->selectionSimilarityLimitBasicSlider().setVisible(showBasicSimilarityLimit);

    const auto detection = currentAnalysisCache();
    const auto detectSharedHint = std::to_string(detection ? detection->detection.cycles.size() : 0U) +
                                  " detected  |  " + std::to_string(workflow.availableCycleIds().size()) +
                                  (thresholdUniqueSelected ? " unique" : " available") + "  |  " +
                                  std::to_string(workflow.chainCycleIds().size()) + " in chain";
    detectView_->detectSharedSettingsHint().setText(detectSharedHint, juce::dontSendNotification);

    if (detectView_->advancedSettingsViewport() != nullptr)
    {
        detectView_->advancedSettingsViewport()->setVisible(detectAdvancedVisible);
    }

    detectView_->resetDetectionButton().setVisible(true);
    detectView_->resetSelectionButton().setVisible(true);
    detectView_->detectSharedSettingsHint().setVisible(detectBasicVisible);
    detectView_->detectTargetFrameInfo().setVisible(true);
    detectView_->detectTargetFrameChangeButton().setVisible(true);
    detectView_->detectAdvancedTierHint().setVisible(!detectBasicVisible);
    exportView_->targetFrameBox().setVisible(true);
    libraryView_->targetFrameLabel().setVisible(true);
    libraryView_->targetFrameBox().setVisible(true);
    exportView_->sampleRateBox().setVisible(true);
    exportView_->frameLengthBox().setVisible(true);
    exportView_->resamplerPolicyBox().setVisible(!exportBasicVisible);
    exportView_->ditherModeBox().setVisible(!exportBasicVisible);
    exportView_->numBinsBox().setVisible(!exportBasicVisible);
    exportView_->resetExportButton().setVisible(true);
    exportView_->openExportDirButton().setVisible(true);
    exportView_->sharedSettingsHintLabel().setVisible(exportBasicVisible);
    exportView_->advancedTierHintLabel().setVisible(!exportBasicVisible);

    updateDetectAdvancedHelperText();
}

void MainPanel::refreshControlEnablement()
{
    const auto runtimeState = workflow.runtimeState();
    const auto isIdle = runtimeState == RuntimeState::Idle;
    const auto isRunning = runtimeState == RuntimeState::Running;
    const auto isCanceling = runtimeState == RuntimeState::Canceling;
    const auto isBusy = isRunning || isCanceling;
    const auto cache = currentAnalysisCache();
    const auto importSampleCount = importView_->importFrameView().sampleCount();

    importView_->setImportActionsEnabled(
        workflow.isActionEnabled(ShortcutAction::ImportFiles), isIdle && !workflow.queuedSources().empty(),
        !isBusy, !isBusy && importView_->getSelectedRecentIndex() > constants::kListNoSelection,
        isIdle && importSampleCount > kNoSamples, isIdle && importSampleCount > kNoSamples);

    detectView_->analyzeButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Analyze));
    const auto hasAnalysisCache = cache != nullptr;
    const auto canEditCandidate = isIdle && hasAnalysisCache && focusedAnalyzeRow() >= constants::kListFirstRow;
    detectView_->boundaryEditToggle().setEnabled(canEditCandidate);
    detectView_->boundarySnapZeroCrossingToggle().setEnabled(canEditCandidate);
    if (!hasAnalysisCache)
    {
        detectBoundaryEditModeEnabled = false;
    }
    detectView_->detectFrameView().setBoundaryEditingEnabled(detectBoundaryEditModeEnabled && canEditCandidate);
    detectView_->detectFrameView().setBoundarySnapToZeroCrossingEnabled(detectBoundarySnapToZeroCrossingEnabled);
    detectView_->boundaryEditToggle().setToggleState(detectBoundaryEditModeEnabled, juce::dontSendNotification);
    detectView_->boundarySnapZeroCrossingToggle().setToggleState(detectBoundarySnapToZeroCrossingEnabled,
                                                                 juce::dontSendNotification);
    detectView_->reextractButton().setEnabled(isIdle && canReextract());
    detectView_->resetBoundariesButton().setEnabled(isIdle && hasAnalysisCache && workflow.hasCycleCorrections());
    detectView_->detectModeBox().setEnabled(isIdle);
    detectView_->detectMinCycleLengthSlider().setEnabled(isIdle);
    detectView_->detectMaxCycleLengthSlider().setEnabled(isIdle);
    detectView_->detectCycleToleranceSlider().setEnabled(isIdle);
    detectView_->detectZcHysteresisSlider().setEnabled(isIdle);
    detectView_->detectZcModeBox().setEnabled(isIdle);
    detectView_->detectAdaptiveToleranceToggle().setEnabled(isIdle);
    detectView_->detectConsensusThresholdSlider().setEnabled(isIdle);
    detectView_->detectMinCycleRmsSlider().setEnabled(isIdle);
    detectView_->detectMaxBoundaryOffsetSlider().setEnabled(isIdle);
    detectView_->detectMaxCyclesModeCSlider().setEnabled(isIdle);
    detectView_->detectEnableSpectralToggle().setEnabled(isIdle);
    detectView_->selectionStrategyBox().setEnabled(isIdle);
    detectView_->selectionBalanceByBox().setEnabled(isIdle);
    detectView_->selectionNumBinsBox().setEnabled(isIdle);
    const auto thresholdUniqueSelected = workflow.selectionSettings().strategy == selection::Strategy::ThresholdUnique;
    detectView_->selectionSimilarityLimitBasicSlider().setEnabled(isIdle && thresholdUniqueSelected);
    detectView_->selectionSimilarityLimitSlider().setEnabled(isIdle && thresholdUniqueSelected);
    detectView_->selectionSeedEditor().setEnabled(isIdle);
    detectView_->selectionUnboundedToggle().setEnabled(isIdle);
    detectView_->selectionChainLimitBox().setEnabled(isIdle && detectView_->selectionUnboundedToggle().getToggleState());
    detectView_->selectionMinConfidenceEditor().setEnabled(isIdle);
    detectView_->selectionCentroidRangeEditor().setEnabled(isIdle);
    detectView_->selectionF0RangeEditor().setEnabled(isIdle);
    detectView_->runtimePresetBox().setEnabled(isIdle);
    detectView_->applyRuntimePresetButton().setEnabled(isIdle);
    detectView_->saveRuntimePresetButton().setEnabled(isIdle);
    detectView_->duplicateRuntimePresetButton().setEnabled(isIdle);
    detectView_->renameRuntimePresetButton().setEnabled(isIdle);
    detectView_->resetRuntimePresetButton().setEnabled(isIdle && detectView_->presetModified());
    detectView_->deleteRuntimePresetButton().setEnabled(isIdle);
    detectView_->resetDetectionButton().setEnabled(isIdle);
    detectView_->resetSelectionButton().setEnabled(isIdle);
    detectView_->autoPickButton().setEnabled(isIdle && !workflow.availableCycleIds().empty());
    detectView_->repickButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Repick));
    detectView_->generateChainSetButton().setEnabled(workflow.isActionEnabled(ShortcutAction::GenerateChainSet));
    detectView_->previewButton().setEnabled(workflow.isActionEnabled(ShortcutAction::TogglePreview));
    libraryView_->previewButton().setEnabled(workflow.isActionEnabled(ShortcutAction::TogglePreview));
    exportView_->previewButton().setEnabled(workflow.preview().active ||
        (isIdle && selectedChainIndex() > constants::kListNoSelection));
    settingsView().outputDeviceBox().setEnabled(workflow.isActionEnabled(ShortcutAction::OpenDeviceSettings));

    libraryView_->addCycleButton().setEnabled(isIdle && !libraryCycleIds.empty());
    libraryView_->removeCycleButton().setEnabled(isIdle && selectedChainIndex() > constants::kListNoSelection);
    const auto singleChainSelection = libraryView_->chainList().getNumSelectedRows() == 1;
    libraryView_->moveUpButton().setEnabled(isIdle && singleChainSelection && selectedChainIndex() > constants::kListFirstRow);
    libraryView_->moveDownButton().setEnabled(
        isIdle && singleChainSelection && selectedChainIndex() > constants::kListNoSelection &&
        selectedChainIndex() + constants::kListRowStep < static_cast<int>(workflow.chainCycleIds().size()));
    libraryView_->swapEndsButton().setEnabled(isIdle && workflow.chainCycleIds().size() >= kMinSwappableChainSize);
    libraryView_->librarySortModeBox().setEnabled(isIdle && !libraryCycleIds.empty());
    libraryView_->librarySortButton().setEnabled(isIdle && !libraryCycleIds.empty());
    libraryView_->chainSortModeBox().setEnabled(isIdle && !workflow.chainCycleIds().empty());
    libraryView_->chainSortButton().setEnabled(isIdle && !workflow.chainCycleIds().empty());
    settingsView().setFolderChoiceEnabled(isIdle);
    settingsController_->refreshView();
    exportView_->targetLengthCyclesToggle().setEnabled(isIdle);
    exportView_->cycleFilenameTemplateEditor().setEnabled(isIdle);
    libraryView_->sendToExportButton().setEnabled(isIdle && (!workflow.chainCycleIds().empty() || !workflow.selectedCycleIds().empty()));
    libraryView_->undoButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Undo));
    libraryView_->redoButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Redo));

    exportView_->exportButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Export));
    exportView_->targetFrameBox().setEnabled(isIdle);
    libraryView_->targetFrameBox().setEnabled(isIdle);
    detectView_->detectTargetFrameChangeButton().setEnabled(isIdle);
    exportView_->sampleRateBox().setEnabled(isIdle);
    exportView_->frameLengthBox().setEnabled(isIdle);
    exportView_->resamplerPolicyBox().setEnabled(isIdle);
    exportView_->ditherModeBox().setEnabled(isIdle);
    exportView_->numBinsBox().setEnabled(isIdle);
    exportView_->resetExportButton().setEnabled(isIdle);
    exportView_->openExportDirButton().setEnabled(!lastSuccessfulExportDir.empty());
    exportView_->cancelButton().setEnabled(workflow.isActionEnabled(ShortcutAction::Cancel));
    const auto showsError = isIdle && workflow.lastError().has_value();
    dismissErrorButton.setVisible(showsError);
    dismissErrorButton.setEnabled(showsError);
    cancelOperationButton.setVisible(isBusy);
    cancelOperationButton.setEnabled(isRunning);
    exportView_->dismissCrashNoticeButton().setEnabled(workflow.crashNotice().has_value() &&
                                                       !workflow.crashNotice()->dismissed);
}

void MainPanel::refreshDiagnosticsPanel()
{
    const auto runtimeState = workflow.runtimeState();
    const auto isBusy = runtimeState == RuntimeState::Running || runtimeState == RuntimeState::Canceling;
    std::ostringstream text;
    const auto line = [&text](const std::string &entry) {
        if (text.tellp() > 0)
            text << '\n';
        text << entry;
    };
    const auto section = [&line](const char *heading, const std::vector<std::string> &entries) {
        std::vector<std::pair<std::string, int>> counted;
        for (const auto &entry : entries)
        {
            const auto it = std::find_if(counted.begin(), counted.end(),
                                         [&entry](const auto &item) { return item.first == entry; });
            if (it != counted.end())
                ++it->second;
            else
                counted.emplace_back(entry, 1);
        }
        if (counted.empty())
            return;
        line(heading);
        for (const auto &[entry, count] : counted)
            line("- " + entry + (count > 1 ? " (x" + std::to_string(count) + ")" : std::string{}));
    };

    if (const auto progressLine = workerProgressLine(); !progressLine.empty())
        line(progressLine);
    if (isBusy)
        line("Settings are locked until the current operation finishes.");
    if (workflow.lastError())
    {
        auto entry = std::string("Error: ") + workflow.lastError()->message;
        if (!workflow.lastErrorDetail().empty())
            entry += " (" + workflow.lastErrorDetail() + ")";
        line(entry);
    }
    if (workflow.crashNotice() && !workflow.crashNotice()->dismissed)
    {
        line("Crash: " + workflow.crashNotice()->timestamp + " | " + workflow.crashNotice()->causeSummary + " | " +
             core::storage::pathToUtf8(workflow.crashNotice()->diagnosticsPath));
    }
    section("Recent activity:", activityNotes);
    section("Warnings:", workflow.recoverableDiagnostics());
    section("Settings:", settingsStartupDiagnostics);
    if (text.tellp() == 0)
        line("No problems reported.");

    if (exportView_->detailsToggle().getToggleState())
    {
        line("");
        line("Technical details:");
        line(std::string("wfcTTL version: ") + core::kAppVersion);
        std::ostringstream preview;
        preview << "Preview gain: " << workflow.preview().gainDb << " dB"
                << (workflow.preview().muted ? " | muted" : "") << " | underruns: " << workflow.preview().underruns
                << " | reopen attempts: " << workflow.preview().reopenAttempts;
        line(preview.str());
        if (const auto cache = currentAnalysisCache(); cache != nullptr)
        {
            line(helpers::LabelFormatter::buildModeGuidance(cache->detection));
            line(helpers::LabelFormatter::buildDetectionTelemetry(cache->detection.telemetry));
        }
    }

    const auto diagnosticsText = juce::String(text.str());
    if (workflow.currentTab() == WorkflowTab::ChainExport && diagnosticsText != lastDiagnosticsText)
    {
        exportView_->diagnosticsView().setText(diagnosticsText, juce::dontSendNotification);
        exportView_->diagnosticsView().setCaretPosition(kNoDiagnosticsChars);
        lastDiagnosticsText = diagnosticsText;
    }
}

void MainPanel::refreshListModelsIfNeeded()
{
    auto &cycleGrid = detectView_->cycleGrid();
    cycleGrid.setCycles(workflow.availableCycleIds());
    cycleGrid.setSelectedCycleIndex(focusedAnalyzeRow());
    if (lastAppliedListRowsRevision != listRowsRevision)
    {
        importView_->refreshFileLists();
        libraryView_->libraryCyclesList().updateContent();
        libraryView_->chainList().updateContent();
        libraryView_->libraryCyclesList().repaint();
        libraryView_->chainList().repaint();
        lastAppliedListRowsRevision = listRowsRevision;
        if (focusedCycleOrigin == FocusedCycleOrigin::ChainList)
        {
            selectFocusedCycleFromChainRow(libraryView_->chainList().getSelectedRow());
        }
    }
}

void MainPanel::syncLibrarySelectionFromWorkflow()
{
    const juce::ScopedValueSetter<bool> selectionSyncGuard(librarySelectionSyncInProgress, true);
    const auto &storedSelection = workflow.selectedCycleIds();
    std::vector<std::string> validSelection;
    validSelection.reserve(storedSelection.size());

    std::vector<int> rowsToSelect;
    rowsToSelect.reserve(storedSelection.size());
    for (const auto &stableId : storedSelection)
    {
        const auto it = std::find(libraryCycleStableKeys.begin(), libraryCycleStableKeys.end(), stableId);
        if (it == libraryCycleStableKeys.end())
        {
            continue;
        }
        const auto row = static_cast<int>(std::distance(libraryCycleStableKeys.begin(), it));
        validSelection.push_back(stableId);
        rowsToSelect.push_back(row);
    }

    if (validSelection != storedSelection)
    {
        workflow.setSelectedCycleIds(validSelection);
    }

    libraryView_->libraryCyclesList().deselectAllRows();
    for (const auto row : rowsToSelect)
    {
        libraryView_->libraryCyclesList().selectRow(row, true, false);
    }
}

void MainPanel::refreshChildControllers()
{
    if (detectController_ != nullptr)
    {
        detectController_->refreshView();
    }
    if (libraryController_ != nullptr)
    {
        libraryController_->refreshView();
    }
    if (exportController_ != nullptr)
    {
        exportController_->refreshView();
    }
}

}

