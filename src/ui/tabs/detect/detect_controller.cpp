// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/detect/detect_controller.h"

#include <limits>
#include <algorithm>
#include <cmath>
#include <utility>

#include "app/preset_manager.h"
#include "core/constants.h"
#include "ui/helpers/label_formatter.h"
#include "ui/main-panel.h"
#include "ui/main-panel_ui_ids.h"
#include "ui/settings_text_codec.h"
#include "ui/tabs/detect/detect_model.h"
#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

namespace {
constexpr int kInvalidPresetItemId = 0;
constexpr int kDefaultPresetItemId = 1;
constexpr char kDefaultPresetId[] = "builtin.analysis";
constexpr char kTargetCountPrefix[] = "Target Count: ";
}

namespace panel_ids = david303ttl::wfcTTL::ui::panel_ids;

DetectController::DetectController(DetectModel &model, DetectView &view,
                                   david303ttl::wfcTTL::ui::IWorkflowDetectPort &detectPort,
                                   david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                                   david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                                   david303ttl::wfcTTL::ui::MainPanel &panel,
                                   david303ttl::wfcTTL::app::PresetManager &presetManager)
    : model_(model), view_(view), detectPort_(detectPort), exportPort_(exportPort), runtimePort_(runtimePort),
      panel_(panel), presetManager_(presetManager)
{
}

void DetectController::initialize()
{
    view_.onAnalyzeClicked = [this]() { handleAnalyzeClicked(); };
    view_.onReextractClicked = [this]() { handleReextractClicked(); };
    view_.onResetBoundariesClicked = [this]() { handleResetBoundariesClicked(); };
    view_.onAutoPickClicked = [this]() { handleAutoPickClicked(); };
    view_.onRepickClicked = [this]() { handleRepickClicked(); };
    view_.onGenerateChainSetClicked = [this]() { handleGenerateChainSetClicked(); };
    view_.onPreviewClicked = [this]() { handlePreviewClicked(); };

    view_.onBoundaryEditToggled = [this](bool enabled) { handleBoundaryEditToggled(enabled); };
    view_.onBoundarySnapToggled = [this](bool enabled) { handleBoundarySnapToggled(enabled); };
    view_.onBoundariesChanged = [this](const std::vector<int> &b) { handleBoundariesChanged(b); };
    view_.onBoundaryDragEnded = [this]() {
        if (std::exchange(boundaryDragChanged_, false))
        {
            panel_.refreshLibraryScopeFromFocus();
            panel_.refreshView();
        }
    };

    view_.onDetectModeChanged = [this](int id) { handleDetectModeChanged(id); };
    view_.onMinCycleLengthChanged = [this](double v) { handleMinCycleLengthChanged(v); };
    view_.onMaxCycleLengthChanged = [this](double v) { handleMaxCycleLengthChanged(v); };
    view_.onCycleToleranceChanged = [this](double v) { handleCycleToleranceChanged(v); };
    view_.onZcHysteresisChanged = [this](double v) { handleZcHysteresisChanged(v); };
    view_.onZcModeChanged = [this](int id) { handleZcModeChanged(id); };
    view_.onAdaptiveToleranceToggled = [this](bool e) { handleAdaptiveToleranceToggled(e); };
    view_.onConsensusThresholdChanged = [this](double v) { handleConsensusThresholdChanged(v); };
    view_.onMinCycleRmsChanged = [this](double v) { handleMinCycleRmsChanged(v); };
    view_.onMaxBoundaryOffsetChanged = [this](double v) { handleMaxBoundaryOffsetChanged(v); };
    view_.onMaxCyclesModeCChanged = [this](double v) { handleMaxCyclesModeCChanged(v); };
    view_.onEnableSpectralToggled = [this](bool e) { handleEnableSpectralToggled(e); };

    view_.onSelectionStrategyChanged = [this](int id) { handleSelectionStrategyChanged(id); };
    view_.onBalanceByChanged = [this](int id) { handleBalanceByChanged(id); };
    view_.onNumBinsChanged = [this](int n) { handleNumBinsChanged(n); };
    view_.onSimilarityLimitChanged = [this](double v) { handleSimilarityLimitChanged(v); };
    view_.onSeedChanged = [this](const std::string &t) { handleSeedChanged(t); };
    view_.onUnboundedToggled = [this](bool e) { handleUnboundedToggled(e); };
    view_.onChainLimitChanged = [this](int n) { handleChainLimitChanged(n); };
    view_.onMinConfidenceChanged = [this](const std::string &t) { handleMinConfidenceChanged(t); };
    view_.onCentroidRangeChanged = [this](const std::string &t) { handleCentroidRangeChanged(t); };
    view_.onF0RangeChanged = [this](const std::string &t) { handleF0RangeChanged(t); };

    view_.onRuntimePresetSelected = [this](int id) { handleRuntimePresetSelected(id); };
    view_.onApplyPresetClicked = [this]() { handleApplyPresetClicked(); };
    view_.onSavePresetClicked = [this]() { handleSavePresetClicked(); };
    view_.onDeletePresetClicked = [this]() { handleDeletePresetClicked(); };
    view_.onDuplicatePresetClicked = [this]() { handleDuplicatePresetClicked(); };
    view_.onRenamePresetClicked = [this]() { handleRenamePresetClicked(); };
    view_.onResetPresetClicked = [this]() { handleResetPresetClicked(); };
    view_.onResetDetectionClicked = [this]() { handleResetDetectionClicked(); };
    view_.onResetSelectionClicked = [this]() { handleResetSelectionClicked(); };

    view_.onPreviewGainChanged = [this](double v) { handlePreviewGainChanged(v); };
    view_.onPreviewMuteToggled = [this](bool e) { handlePreviewMuteToggled(e); };
    view_.onSettingsDragStarted = [this]() { handleSettingsDragStarted(); };
    view_.onSettingsDragEnded = [this]() { handleSettingsDragEnded(); };

    view_.onTierBasicClicked = [this](bool) { handleTierBasicClicked(true); };
    view_.onTierAdvancedClicked = [this](bool) { handleTierAdvancedClicked(true); };

    view_.onSectionExpansionChanged = [this](int i, bool e) { handleSectionExpansionChanged(i, e); };

    view_.onTargetFrameChangeClicked = [this]() { handleTargetFrameChangeClicked(); };

    view_.onCycleSelected = [this](int row) { handleCycleSelected(row); };

    view_.onRemoveSelectedClicked = [this]() { handleRemoveSelectedClicked(); };
    view_.onSnapToZeroCrossingClicked = [this]() { handleSnapToZeroCrossingClicked(); };
    view_.onSetCycleQualityClicked = [this](int row, bool good) { handleSetCycleQuality(row, good); };
    view_.onCycleNotesChanged = [this](int row, const std::string &notes) { handleCycleNotesChanged(row, notes); };
    view_.onUndoClicked = [this]() { handleUndoClicked(); };
    view_.onRedoClicked = [this]() { handleRedoClicked(); };

    refreshPresetList();
    refreshView();
}

void DetectController::refreshView()
{
    updateDetectionSettingsInView();
    updateSelectionSettingsInView();
    updatePresetStateInView();
    updateBoundarySettingsInView();
    updatePreviewSettingsInView();
    updateTierInView();
    updateSectionExpansionInView();
    updateTargetFrameInfo();
    updateCurationInView();
}

void DetectController::commitUiStateChange(const bool forceRefresh)
{
    if (settingsDragActive_ && !forceRefresh)
    {
        pendingDragRefresh_ = true;
        return;
    }

    panel_.persistUserSettings();
    panel_.refreshView();
    pendingDragRefresh_ = false;
    const auto analyze = std::exchange(pendingAnalysis_, false);
    const auto filter = std::exchange(pendingFilter_, false);
    if ((!analyze && !filter) || !view_.analyzeButton().isEnabled())
    {
        return;
    }
    const auto &workflow = panel_.workflowModel();
    if (workflow.hasCycleCorrections() || workflow.hasCycleAnnotations() || panel_.canReextract())
    {
        view_.setStatus("Unsaved edits. Run Analyze to replace edited cycles.", true);
        return;
    }
    panel_.runAnalyzeOperation(!analyze);
}

void DetectController::handleAnalyzeClicked()
{
    panel_.runAnalyzeOperation();
}

void DetectController::handleReextractClicked()
{
    panel_.runReextractOperation();
}

void DetectController::handleResetBoundariesClicked()
{
    const auto previousSpan = focusedSpan();
    detectPort_.resetCycleCorrections();
    refreshAfterCorrection(previousSpan);
}

void DetectController::handleAutoPickClicked()
{
    panel_.runSelectionOperation(WorkerOperation::AutoPick);
}

void DetectController::handleRepickClicked()
{
    auto settings = model_.selectionSettings();
    settings.seed = settings.seed < std::numeric_limits<int>::max() ? settings.seed + 1 : 0;
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.runSelectionOperation(WorkerOperation::Repick);
}

void DetectController::handleGenerateChainSetClicked()
{
    panel_.runSelectionOperation(WorkerOperation::GenerateChainSet);
}

void DetectController::handlePreviewClicked()
{
    if (runtimePort_.preview().active)
    {
        panel_.stopPreviewPlayback();
        runtimePort_.stopPreview();
    }
    else
    {
        if (panel_.startPreviewPlayback())
        {
            static_cast<void>(runtimePort_.startPreview());
        }
    }
    panel_.refreshView();
}

void DetectController::handleBoundaryEditToggled(bool enabled)
{
    boundaryDragChanged_ = false;
    panel_.setDetectBoundaryEditModeEnabled(enabled);
    panel_.refreshDetectScopeFromFocus();
    panel_.refreshView();
}

void DetectController::handleBoundarySnapToggled(bool enabled)
{
    panel_.setDetectBoundarySnapToZeroCrossingEnabled(enabled);
    panel_.refreshView();
}

void DetectController::handleBoundariesChanged(const std::vector<int> &boundaries)
{
    if (!panel_.detectBoundaryEditModeEnabledState() || boundaries.size() != 2U)
    {
        return;
    }

    const auto id = detectPort_.getCycleId(panel_.focusedAnalyzeRow());
    if (detectPort_.editCycleBoundaries(id, boundaries[0], boundaries[1], !boundaryDragChanged_))
    {
        boundaryDragChanged_ = true;
        updateBoundarySettingsInView();
        updateUndoRedoState();
        panel_.refreshFocusedPreview();
    }
    else
    {
        updateBoundarySettingsInView();
    }
}

void DetectController::handleDetectModeChanged(int modeId)
{
    auto settings = model_.detectionSettings();
    settings.mode = panel_ids::detectModeFromItemId(modeId);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleMinCycleLengthChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.minCycleLength = static_cast<int>(std::lround(value));
    const auto previousMaxCycleLength = settings.maxCycleLength;
    if (settings.maxCycleLength < settings.minCycleLength)
    {
        settings.maxCycleLength = settings.minCycleLength;
    }
    static_cast<void>(model_.setDetectionSettings(settings));
    if (settings.maxCycleLength != previousMaxCycleLength)
    {
        view_.setMaxCycleLength(static_cast<double>(settings.maxCycleLength));
    }
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleMaxCycleLengthChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.maxCycleLength = static_cast<int>(std::lround(value));
    const auto previousMinCycleLength = settings.minCycleLength;
    if (settings.minCycleLength > settings.maxCycleLength)
    {
        settings.minCycleLength = settings.maxCycleLength;
    }
    static_cast<void>(model_.setDetectionSettings(settings));
    if (settings.minCycleLength != previousMinCycleLength)
    {
        view_.setMinCycleLength(static_cast<double>(settings.minCycleLength));
    }
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleCycleToleranceChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.cycleLengthTolerance = static_cast<float>(value);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleZcHysteresisChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.zcHysteresisRatio = static_cast<float>(value);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleZcModeChanged(int modeId)
{
    auto settings = model_.detectionSettings();
    settings.zcMode = panel_ids::zcModeFromItemId(modeId);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleAdaptiveToleranceToggled(bool enabled)
{
    auto settings = model_.detectionSettings();
    settings.adaptiveTolerance = enabled;
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleConsensusThresholdChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.consensusThreshold = static_cast<float>(value);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleMinCycleRmsChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.minCycleRms = static_cast<float>(value);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleMaxBoundaryOffsetChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.maxBoundaryOffset = static_cast<float>(value);
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleMaxCyclesModeCChanged(double value)
{
    auto settings = model_.detectionSettings();
    settings.maxCyclesModeC = static_cast<int>(std::lround(value));
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleEnableSpectralToggled(bool enabled)
{
    auto settings = model_.detectionSettings();
    settings.enableSpectral = enabled;
    static_cast<void>(model_.setDetectionSettings(settings));
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleSelectionStrategyChanged(int strategyId)
{
    auto settings = model_.selectionSettings();
    settings.strategy = panel_ids::strategyFromItemId(strategyId);
    static_cast<void>(model_.setSelectionSettings(settings));
    pendingFilter_ = true;
    commitUiStateChange();
}

void DetectController::handleBalanceByChanged(int axisId)
{
    auto settings = model_.selectionSettings();
    settings.balanceBy = panel_ids::balanceAxisFromItemId(axisId);
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleNumBinsChanged(int numBins)
{
    auto settings = model_.selectionSettings();
    settings.numBins = numBins;
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleSimilarityLimitChanged(double value)
{
    auto settings = model_.selectionSettings();
    settings.similarityLimit = static_cast<float>(value);
    static_cast<void>(model_.setSelectionSettings(settings));
    pendingFilter_ = true;
    commitUiStateChange();
}

void DetectController::handleSeedChanged(const std::string &text)
{
    bool parsedOk = false;
    auto settings = model_.selectionSettings();
    const auto seed = text_codec::parseOptionalInt(text, parsedOk);
    settings.seed = seed.value_or(core::constants::kDefaultSelectionSeed);
    if (!parsedOk)
    {
        view_.setOperationStatus("Invalid seed value");
        return;
    }
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleUnboundedToggled(bool enabled)
{
    auto settings = model_.selectionSettings();
    settings.unbounded = enabled;
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleChainLimitChanged(int chainLimit)
{
    auto settings = model_.selectionSettings();
    settings.chainLimit = chainLimit;
    static_cast<void>(model_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleMinConfidenceChanged(const std::string &text)
{
    bool parsedOk = false;
    auto settings = model_.selectionSettings();
    settings.prefilterRules.minConfidence = text_codec::parseOptionalFloat(text, parsedOk);
    applyPrefilter(settings, parsedOk);
}

void DetectController::applyPrefilter(const SelectionSettings &settings, const bool parsed)
{
    if (!parsed)
    {
        view_.setOperationStatus("Enter a finite number or a comma-separated range.");
        return;
    }
    const auto validation = selection::validateConfig(settings.toSelectorConfig());
    if (!validation)
    {
        view_.setOperationStatus(validation.error().message);
        return;
    }
    if (model_.setSelectionSettings(settings))
    {
        panel_.persistUserSettings();
        panel_.refreshView();
        return;
    }
    view_.setOperationStatus("Selection settings conflict with the current pipeline configuration.");
}

void DetectController::handleCentroidRangeChanged(const std::string &text)
{
    bool parsedOk = false;
    auto settings = model_.selectionSettings();
    settings.prefilterRules.centroidRangeHz = text_codec::parseOptionalRange(text, parsedOk);
    applyPrefilter(settings, parsedOk);
}

void DetectController::handleF0RangeChanged(const std::string &text)
{
    bool parsedOk = false;
    auto settings = model_.selectionSettings();
    settings.prefilterRules.f0RangeHz = text_codec::parseOptionalRange(text, parsedOk);
    applyPrefilter(settings, parsedOk);
}

void DetectController::handleRuntimePresetSelected(int presetId)
{
    selectedRuntimePresetId_ = presetId;
    if (presetIdByItemId_.contains(presetId))
    {
        sourceRuntimePresetId_ = presetId;
    }
}

void DetectController::applyPresetRecord(const app::DetectionPresetRecord &record, const std::string &doneStatus)
{
    auto exportSettings = record.exportSettings;
    exportSettings.setSampleRate(exportPort_.exportSettings().sampleRate);
    if (!exportPort_.setPipelineSettings(record.detection, record.selection, exportSettings))
    {
        view_.setOperationStatus("Failed to apply preset");
        return;
    }
    appliedPresetId_ = record.id;
    view_.setOperationStatus(doneStatus);
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleApplyPresetClicked()
{
    const auto it = presetIdByItemId_.find(selectedRuntimePresetId_);
    const auto preset = it == presetIdByItemId_.end() ? std::nullopt : presetManager_.findDetectionPreset(it->second);
    if (!preset.has_value())
    {
        view_.setOperationStatus("Preset not found");
        return;
    }
    applyPresetRecord(*preset, "Preset applied");
}

void DetectController::handleSavePresetClicked()
{
    const auto name = view_.runtimePresetName();
    const auto savedId = presetManager_.saveDetectionPreset(name, exportPort_.detectionSettings(),
                                                            exportPort_.selectionSettings(),
                                                            exportPort_.exportSettings());
    if (!savedId)
    {
        view_.setOperationStatus(presetManager_.presetNameError(name, true).value_or("Failed to save preset"));
        return;
    }

    appliedPresetId_ = *savedId;
    refreshPresetList(*savedId);
    view_.setOperationStatus("Preset saved");
}

void DetectController::handleDeletePresetClicked()
{
    const auto it = presetIdByItemId_.find(selectedRuntimePresetId_);
    if (it == presetIdByItemId_.end())
    {
        view_.setOperationStatus("Preset not found");
        return;
    }

    if (!presetManager_.deleteDetectionPreset(it->second))
    {
        view_.setOperationStatus("Delete failed (built-in presets cannot be removed)");
        return;
    }

    if (appliedPresetId_ == it->second)
    {
        appliedPresetId_.clear();
    }
    refreshPresetList();
    view_.setOperationStatus("Preset deleted");
}

void DetectController::handleDuplicatePresetClicked()
{
    const auto source = presetIdByItemId_.find(sourceRuntimePresetId_);
    if (source == presetIdByItemId_.end())
    {
        view_.setOperationStatus("Preset not found");
        return;
    }
    const auto name = view_.runtimePresetName();
    const auto copyId = presetManager_.duplicateDetectionPreset(source->second, name);
    if (!copyId)
    {
        view_.setOperationStatus(presetManager_.presetNameError(name, false).value_or("Failed to duplicate preset"));
        return;
    }
    refreshPresetList(*copyId);
    view_.setOperationStatus("Preset duplicated");
}

void DetectController::handleRenamePresetClicked()
{
    const auto source = presetIdByItemId_.find(sourceRuntimePresetId_);
    if (source == presetIdByItemId_.end())
    {
        view_.setOperationStatus("Preset not found");
        return;
    }
    const auto *record = findCachedPreset(source->second);
    if (record == nullptr || record->builtIn)
    {
        view_.setOperationStatus("Built-in presets cannot be renamed");
        return;
    }
    const auto name = view_.runtimePresetName();
    const auto renamedId = presetManager_.renameDetectionPreset(source->second, name);
    if (!renamedId)
    {
        view_.setOperationStatus(presetManager_.presetNameError(name, false).value_or("Failed to rename preset"));
        return;
    }
    if (appliedPresetId_ == source->second)
    {
        appliedPresetId_ = *renamedId;
    }
    refreshPresetList(*renamedId);
    view_.setOperationStatus("Preset renamed");
}

void DetectController::handleResetPresetClicked()
{
    const auto *record = findCachedPreset(appliedPresetId_);
    if (record == nullptr)
    {
        view_.setOperationStatus("Apply a preset first");
        return;
    }
    applyPresetRecord(*record, "Settings reset to " + record->name);
}

void DetectController::handleResetDetectionClicked()
{
    model_.resetDetectionSettings();
    pendingAnalysis_ = true;
    commitUiStateChange();
}

void DetectController::handleResetSelectionClicked()
{
    model_.resetSelectionSettings();
    pendingFilter_ = true;
    commitUiStateChange();
}

void DetectController::handlePreviewGainChanged(double gainDb)
{
    model_.setPreviewGainDb(static_cast<float>(gainDb));
    panel_.updatePreviewRuntimeGainMute();
    commitUiStateChange();
}

void DetectController::handlePreviewMuteToggled(bool muted)
{
    model_.setPreviewMuted(muted);
    panel_.updatePreviewRuntimeGainMute();
    panel_.persistUserSettings();
    panel_.refreshView();
}

void DetectController::handleSettingsDragStarted()
{
    settingsDragActive_ = true;
}

void DetectController::handleSettingsDragEnded()
{
    settingsDragActive_ = false;
    if (pendingDragRefresh_)
    {
        commitUiStateChange(true);
    }
}

void DetectController::handleTierBasicClicked(bool)
{
    model_.setCurrentTier(SettingsTier::Basic);
    panel_.persistUserSettings();
    panel_.refreshView();
    view_.resized();
}

void DetectController::handleTierAdvancedClicked(bool)
{
    model_.setCurrentTier(SettingsTier::Advanced);
    panel_.persistUserSettings();
    panel_.refreshView();
    view_.resized();
}

void DetectController::handleSectionExpansionChanged(int sectionIndex, bool expanded)
{
    model_.setSectionExpanded(sectionIndex, expanded);
    view_.setSectionExpanded(sectionIndex, expanded);
    view_.resized();
    panel_.refreshView();
}

void DetectController::handleTargetFrameChangeClicked()
{
    juce::PopupMenu menu;
    const auto currentTarget = exportPort_.selectionSettings().targetCount;
    for (const auto option : core::constants::kDigitaktFrameCountOptions)
    {
        menu.addItem(option, juce::String(option), true, option == currentTarget);
    }
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&panel_).withItemThatMustBeVisible(currentTarget),
        [safePanel = juce::Component::SafePointer<MainPanel>(&panel_)](const int selected) {
            if (safePanel == nullptr)
            {
                return;
            }
            if (selected < core::constants::kMinValidCycleId)
            {
                safePanel->refreshView();
                return;
            }
            auto settings = safePanel->workflowModel().selectionSettings();
            settings.targetCount = selected;
            static_cast<void>(safePanel->workflowModel().setSelectionSettings(settings));
            safePanel->persistUserSettings();
            safePanel->refreshView();
        });
}

void DetectController::handleCycleSelected(int row)
{
    boundaryDragChanged_ = false;
    panel_.selectFocusedCycleFromAnalyzeRow(row);
    panel_.refreshView();
}

void DetectController::updateDetectionSettingsInView()
{
    const auto settings = model_.detectionSettings();
    view_.setDetectMode(panel_ids::detectModeToItemId(settings.mode));
    view_.detectModeBox().setTooltip(helpers::LabelFormatter::detectionModeChooserHint(settings.mode));
    view_.setMinCycleLength(static_cast<double>(settings.minCycleLength));
    view_.setMaxCycleLength(static_cast<double>(settings.maxCycleLength));
    view_.setCycleTolerance(static_cast<double>(settings.cycleLengthTolerance));
    view_.setZcHysteresis(static_cast<double>(settings.zcHysteresisRatio));
    view_.setZcMode(panel_ids::zcModeToItemId(settings.zcMode));
    view_.setAdaptiveTolerance(settings.adaptiveTolerance);
    view_.setConsensusThreshold(static_cast<double>(settings.consensusThreshold));
    view_.setMinCycleRms(static_cast<double>(settings.minCycleRms));
    view_.setMaxBoundaryOffset(static_cast<double>(settings.maxBoundaryOffset));
    view_.setMaxCyclesModeC(static_cast<double>(settings.maxCyclesModeC));
    view_.setEnableSpectral(settings.enableSpectral);
}

void DetectController::updateSelectionSettingsInView()
{
    const auto settings = model_.selectionSettings();
    view_.setSelectionStrategy(panel_ids::strategyToItemId(settings.strategy));
    view_.setBalanceBy(panel_ids::balanceAxisToItemId(settings.balanceBy));
    view_.setNumBins(settings.numBins);
    view_.setSimilarityLimit(static_cast<double>(settings.similarityLimit));
    view_.setUnbounded(settings.unbounded);
    view_.setChainLimit(settings.chainLimit);
    view_.setSeed(std::to_string(settings.seed));
    view_.setMinConfidence(text_codec::formatOptionalFloat(settings.prefilterRules.minConfidence));
    view_.setCentroidRange(text_codec::formatOptionalRange(settings.prefilterRules.centroidRangeHz));
    view_.setF0Range(text_codec::formatOptionalRange(settings.prefilterRules.f0RangeHz));
}

void DetectController::updateBoundarySettingsInView()
{
    const auto row = panel_.focusedAnalyzeRow();
    const auto span = detectPort_.getCycleBoundaries(row);
    if (panel_.detectBoundaryEditModeEnabledState())
    {
        view_.detectFrameView().setBoundaries(span);
    }
    const auto cache = panel_.currentAnalysisCache();
    if (span.size() == 2U && cache)
    {
        view_.setSelectedCycleSpan(row, cache->sourceStartSample + span[0], cache->sourceStartSample + span[1],
                                   static_cast<int>(cache->input.sampleRate()));
    }
    else
    {
        view_.setSelectedCycleSpan(-1, 0, 0, 0);
    }
}

void DetectController::updatePreviewSettingsInView()
{
    view_.setPreviewGain(static_cast<double>(model_.previewGainDb()));
    view_.setPreviewMute(model_.isPreviewMuted());
}

void DetectController::updateTierInView()
{
    view_.setTier(model_.currentTier());
}

void DetectController::updateSectionExpansionInView()
{
    for (int i = 0; i < kDetectSectionCount; ++i)
    {
        view_.setSectionExpanded(i, model_.isSectionExpanded(i));
    }
}

void DetectController::updateTargetFrameInfo()
{
    const auto targetCount = model_.targetFrameCount();
    view_.setTargetFrameInfo(std::string(kTargetCountPrefix) + std::to_string(targetCount));
}

void DetectController::refreshPresetList(std::string preferredPresetId)
{
    const auto selectedIt = presetIdByItemId_.find(selectedRuntimePresetId_);
    if (preferredPresetId.empty() && selectedIt != presetIdByItemId_.end())
    {
        preferredPresetId = selectedIt->second;
    }

    presetIdByItemId_.clear();
    std::vector<std::pair<int, std::string>> items;
    int itemId = kDefaultPresetItemId;
    int selectedItemId = kInvalidPresetItemId;
    int defaultItemId = kInvalidPresetItemId;

    presets_ = presetManager_.listDetectionPresets();
    for (const auto &preset : presets_)
    {
        items.emplace_back(itemId, preset.name);
        presetIdByItemId_[itemId] = preset.id;
        if (!preferredPresetId.empty() && preset.id == preferredPresetId)
        {
            selectedItemId = itemId;
        }
        if (preset.id == kDefaultPresetId)
        {
            defaultItemId = itemId;
        }
        ++itemId;
    }

    if (items.empty())
    {
        selectedRuntimePresetId_ = kInvalidPresetItemId;
        view_.setRuntimePresetItems(items, selectedRuntimePresetId_);
        return;
    }

    if (selectedItemId <= kInvalidPresetItemId)
    {
        selectedItemId = defaultItemId > kInvalidPresetItemId
                             ? defaultItemId
                             : items.front().first;
    }
    selectedRuntimePresetId_ = selectedItemId;
    sourceRuntimePresetId_ = selectedItemId;
    view_.setRuntimePresetItems(items, selectedRuntimePresetId_);
    updatePresetStateInView();
}

const app::DetectionPresetRecord *DetectController::findCachedPreset(const std::string &presetId) const
{
    const auto it = std::find_if(presets_.begin(), presets_.end(),
                                 [&presetId](const app::DetectionPresetRecord &record) { return record.id == presetId; });
    return it == presets_.end() ? nullptr : &*it;
}

bool DetectController::currentSettingsMatch(const app::DetectionPresetRecord &record) const
{
    return app::PresetManager::matchesDetectionPreset(record, exportPort_.detectionSettings(),
                                                      exportPort_.selectionSettings(), exportPort_.exportSettings());
}

void DetectController::updatePresetStateInView()
{
    if (const auto *applied = findCachedPreset(appliedPresetId_))
    {
        const auto modified = !currentSettingsMatch(*applied);
        view_.setPresetState("Preset: " + applied->name + (modified ? " (modified)" : ""), modified);
        return;
    }
    const auto match = std::find_if(presets_.begin(), presets_.end(),
                                    [this](const app::DetectionPresetRecord &record) { return currentSettingsMatch(record); });
    if (match != presets_.end())
    {
        view_.setPresetState("Preset: " + match->name, false);
        return;
    }
    view_.setPresetState("Custom settings (no preset)", false);
}

void DetectController::handleRemoveSelectedClicked()
{
    const auto row = panel_.focusedAnalyzeRow();
    if (row < 0)
    {
        return;
    }

    const auto cache = panel_.currentAnalysisCache();
    view_.showConfirmationDialog(
        "Remove " + detectPort_.getCycleId(row) + "?",
        [safePanel = juce::Component::SafePointer<MainPanel>(&panel_), row, cache](bool confirmed)
        {
            if (safePanel == nullptr || !confirmed || safePanel->currentAnalysisCache() != cache)
            {
                return;
            }

            auto *controller = safePanel->detectController_.get();
            if (controller == nullptr)
            {
                return;
            }

            const auto previousSpan = controller->focusedSpan();
            const auto previousFocus = controller->detectPort_.focusedCycleId();
            if (controller->detectPort_.removeCycles({row}))
            {
                controller->showOperationFeedback("Remove Cycles", true);
                controller->refreshAfterCorrection(previousSpan,
                                                   previousFocus != controller->detectPort_.focusedCycleId());
            }
        });
}

void DetectController::handleSnapToZeroCrossingClicked()
{
    const auto span = focusedSpan();
    const auto cache = panel_.currentAnalysisCache();
    if (!span || !cache)
    {
        return;
    }

    const auto start = FrameViewComponent::snapBoundarySampleToZeroCrossing(*cache->overview->samples(), span->first);
    const auto end = FrameViewComponent::snapBoundarySampleToZeroCrossing(*cache->overview->samples(), span->second);
    const auto id = detectPort_.getCycleId(panel_.focusedAnalyzeRow());
    if (detectPort_.editCycleBoundaries(id, start, end))
    {
        refreshAfterCorrection(span);
    }
}

void DetectController::handleSetCycleQuality(int row, bool isGood)
{
    detectPort_.setCycleQuality({detectPort_.getCycleId(row)}, isGood);
    panel_.refreshView();
}

void DetectController::handleCycleNotesChanged(int row, const std::string &notes)
{
    detectPort_.setCycleNotes(detectPort_.getCycleId(row), notes);
    updateUndoRedoState();
}

void DetectController::handleUndoClicked()
{
    panel_.applyWorkflowHistory(false);
}

void DetectController::handleRedoClicked()
{
    panel_.applyWorkflowHistory(true);
}

void DetectController::updateUndoRedoState()
{
    const auto &workflow = panel_.workflowModel();
    view_.setUndoRedoEnabled(workflow.isActionEnabled(ShortcutAction::Undo),
                             workflow.isActionEnabled(ShortcutAction::Redo));
}

void DetectController::updateCurationInView()
{
    const auto row = panel_.focusedAnalyzeRow();
    const auto id = detectPort_.getCycleId(row);
    const auto curation = detectPort_.getCycleCuration(id);
    view_.setCycleQuality(row, curation.isGood);
    view_.setCycleNotes(row, curation.notes);
    view_.setManualOperationsEnabled(panel_.workflowModel().runtimeState() == RuntimeState::Idle);
    updateUndoRedoState();
}

std::optional<std::pair<int, int>> DetectController::focusedSpan() const
{
    return detectPort_.effectiveCycleSpan(detectPort_.getCycleId(panel_.focusedAnalyzeRow()));
}

void DetectController::refreshAfterCorrection(const std::optional<std::pair<int, int>> &previousSpan,
                                               bool focusChanged)
{
    if (focusChanged || previousSpan != focusedSpan())
    {
        if (!panel_.detectBoundaryEditModeEnabledState())
        {
            panel_.refreshDetectScopeFromFocus();
        }
        panel_.refreshLibraryScopeFromFocus();
        panel_.refreshFocusedPreview();
    }
    panel_.refreshView();
}

void DetectController::showOperationFeedback(const std::string &operation, bool success)
{
    view_.setOperationStatus(operation + (success ? " succeeded" : " failed"));
}

}
