// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_CONTROLLER_H
#define DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_CONTROLLER_H

#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "app/preset_manager.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_ports/workflow_detect_port.h"
#include "ui/workflow_ports/workflow_export_port.h"
#include "ui/workflow_ports/workflow_runtime_port.h"

namespace david303ttl::wfcTTL::app {
class PresetManager;
}

namespace david303ttl::wfcTTL::ui {
struct MainPanel;
}

namespace david303ttl::wfcTTL::ui::detect {

class DetectModel;
class DetectView;

class DetectController
{
public:
    DetectController(DetectModel &model, DetectView &view,
                     david303ttl::wfcTTL::ui::IWorkflowDetectPort &detectPort,
                     david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                     david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                     david303ttl::wfcTTL::ui::MainPanel &panel,
                     david303ttl::wfcTTL::app::PresetManager &presetManager);

    ~DetectController() = default;

    void initialize();

    void refreshView();

private:

    void handleAnalyzeClicked();
    void handleReextractClicked();
    void handleResetBoundariesClicked();
    void handleAutoPickClicked();
    void handleRepickClicked();
    void handleGenerateChainSetClicked();
    void handlePreviewClicked();

    void handleBoundaryEditToggled(bool enabled);
    void handleBoundarySnapToggled(bool enabled);
    void handleBoundariesChanged(const std::vector<int> &boundaries);

    void handleDetectModeChanged(int modeId);
    void handleMinCycleLengthChanged(double value);
    void handleMaxCycleLengthChanged(double value);
    void handleCycleToleranceChanged(double value);
    void handleZcHysteresisChanged(double value);
    void handleZcModeChanged(int modeId);
    void handleAdaptiveToleranceToggled(bool enabled);
    void handleConsensusThresholdChanged(double value);
    void handleMinCycleRmsChanged(double value);
    void handleMaxBoundaryOffsetChanged(double value);
    void handleMaxCyclesModeCChanged(double value);
    void handleEnableSpectralToggled(bool enabled);

    void handleSelectionStrategyChanged(int strategyId);
    void handleBalanceByChanged(int axisId);
    void handleNumBinsChanged(int numBins);
    void handleSimilarityLimitChanged(double value);
    void handleSeedChanged(const std::string &text);
    void handleUnboundedToggled(bool enabled);
    void handleChainLimitChanged(int chainLimit);
    void handleMinConfidenceChanged(const std::string &text);
    void applyPrefilter(const SelectionSettings &settings, bool parsed);
    void handleCentroidRangeChanged(const std::string &text);
    void handleF0RangeChanged(const std::string &text);

    void handleRuntimePresetSelected(int presetId);
    void handleApplyPresetClicked();
    void handleSavePresetClicked();
    void handleDeletePresetClicked();
    void handleDuplicatePresetClicked();
    void handleRenamePresetClicked();
    void handleResetPresetClicked();
    void handleResetDetectionClicked();
    void handleResetSelectionClicked();

    void handlePreviewGainChanged(double gainDb);
    void handlePreviewMuteToggled(bool muted);
    void handleSettingsDragStarted();
    void handleSettingsDragEnded();

    void handleTierBasicClicked(bool selected);
    void handleTierAdvancedClicked(bool selected);

    void handleSectionExpansionChanged(int sectionIndex, bool expanded);

    void handleTargetFrameChangeClicked();

    void handleCycleSelected(int row);

    void handleRemoveSelectedClicked();

    void handleSnapToZeroCrossingClicked();

    void handleSetCycleQuality(int row, bool isGood);
    void handleCycleNotesChanged(int row, const std::string &notes);

    void handleUndoClicked();
    void handleRedoClicked();

    void updateDetectionSettingsInView();
    void updateSelectionSettingsInView();
    void updateBoundarySettingsInView();
    void updatePreviewSettingsInView();
    void updateTierInView();
    void updateSectionExpansionInView();
    void updateTargetFrameInfo();
    void refreshPresetList(std::string preferredPresetId = {});
    void updatePresetStateInView();
    void applyPresetRecord(const app::DetectionPresetRecord &record, const std::string &doneStatus);
    [[nodiscard]] const app::DetectionPresetRecord *findCachedPreset(const std::string &presetId) const;
    [[nodiscard]] bool currentSettingsMatch(const app::DetectionPresetRecord &record) const;

    void updateUndoRedoState();
    void updateCurationInView();
    [[nodiscard]] std::optional<std::pair<int, int>> focusedSpan() const;
    void refreshAfterCorrection(const std::optional<std::pair<int, int>> &previousSpan, bool focusChanged = false);
    void showOperationFeedback(const std::string &operation, bool success);

    void commitUiStateChange(bool forceRefresh = false);

    DetectModel &model_;
    DetectView &view_;
    david303ttl::wfcTTL::ui::IWorkflowDetectPort &detectPort_;
    david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort_;
    david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort_;
    david303ttl::wfcTTL::ui::MainPanel &panel_;
    david303ttl::wfcTTL::app::PresetManager &presetManager_;

    int selectedRuntimePresetId_{1};
    int sourceRuntimePresetId_{1};
    std::string appliedPresetId_;
    std::vector<app::DetectionPresetRecord> presets_;
    std::unordered_map<int, std::string> presetIdByItemId_;
    bool pendingAnalysis_{false};
    bool pendingFilter_{false};
    bool settingsDragActive_{false};
    bool pendingDragRefresh_{false};
    bool boundaryDragChanged_{false};
};

}

#endif
