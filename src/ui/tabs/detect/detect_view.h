// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_VIEW_H
#define DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_VIEW_H

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/runtime_settings.h"
#include "ui/frame_view.h"
#include "ui/tabs/detect/detect_constants.h"
#include "ui/tabs/detect/cycle_grid.h"

namespace david303ttl::wfcTTL::ui::detect {

namespace detail {
constexpr int kSectionRobustness = 0;
constexpr int kSectionLimits = 1;
constexpr int kSectionSelectionStrategy = 2;
constexpr int kSectionSelectionQuality = 3;
constexpr int kSectionFallbackRules = 4;
constexpr int kSectionPresetOps = 5;
inline constexpr std::array<const char *, kDetectSectionCount> kSectionTitles{
    "Detection: Tracking", "Detection: Cycle Filters", "Selection: Strategy",
    "Selection: Filters",  "Selection: Chain Set",     "Presets"};

inline constexpr std::array<const char *, kDetectSectionCount> kSectionDescriptions{
    "How cycle edges and pitch are tracked. Adjust when a noisy or unstable source finds few cycles.",
    "Rejects quiet or badly cut cycles and caps the All SCW cycle count.",
    "How Auto-Pick spreads its picks across the detected cycles.",
    "Optional rules that drop cycles before picking. Blank fields are off.",
    "How many chains Generate Chain Set builds.",
    "Save, load and manage named sets of Detect settings."};

inline juce::String sectionHeaderLabel(const juce::String &title, bool expanded)
{
    juce::String label;
    label += juce::String::charToString(expanded ? juce::juce_wchar(0x25BC) : juce::juce_wchar(0x25BA));
    label += juce::String::charToString(juce::juce_wchar(' '));
    label += title;
    return label;
}
}

class DetectView : public juce::Component
{
public:
    DetectView();
    ~DetectView() override = default;

    std::function<void()> onAnalyzeClicked;
    std::function<void()> onReextractClicked;
    std::function<void()> onResetBoundariesClicked;
    std::function<void()> onAutoPickClicked;
    std::function<void()> onRepickClicked;
    std::function<void()> onGenerateChainSetClicked;
    std::function<void()> onPreviewClicked;

    std::function<void(bool)> onBoundaryEditToggled;
    std::function<void(bool)> onBoundarySnapToggled;

    std::function<void(int)> onDetectModeChanged;
    std::function<void(double)> onMinCycleLengthChanged;
    std::function<void(double)> onMaxCycleLengthChanged;
    std::function<void(double)> onCycleToleranceChanged;
    std::function<void(double)> onZcHysteresisChanged;
    std::function<void(int)> onZcModeChanged;
    std::function<void(bool)> onAdaptiveToleranceToggled;
    std::function<void(double)> onConsensusThresholdChanged;
    std::function<void(double)> onMinCycleRmsChanged;
    std::function<void(double)> onMaxBoundaryOffsetChanged;
    std::function<void(double)> onMaxCyclesModeCChanged;
    std::function<void(bool)> onEnableSpectralToggled;

    std::function<void(int)> onSelectionStrategyChanged;
    std::function<void(int)> onBalanceByChanged;
    std::function<void(int)> onNumBinsChanged;
    std::function<void(double)> onSimilarityLimitChanged;
    std::function<void(const std::string &)> onSeedChanged;
    std::function<void(bool)> onUnboundedToggled;
    std::function<void(int)> onChainLimitChanged;
    std::function<void(const std::string &)> onMinConfidenceChanged;
    std::function<void(const std::string &)> onCentroidRangeChanged;
    std::function<void(const std::string &)> onF0RangeChanged;

    std::function<void(int)> onRuntimePresetSelected;
    std::function<void()> onApplyPresetClicked;
    std::function<void()> onSavePresetClicked;
    std::function<void()> onDeletePresetClicked;
    std::function<void()> onDuplicatePresetClicked;
    std::function<void()> onRenamePresetClicked;
    std::function<void()> onResetPresetClicked;
    std::function<void()> onResetDetectionClicked;
    std::function<void()> onResetSelectionClicked;

    std::function<void(double)> onPreviewGainChanged;
    std::function<void(bool)> onPreviewMuteToggled;
    std::function<void()> onSettingsDragStarted;
    std::function<void()> onSettingsDragEnded;

    std::function<void(bool)> onTierBasicClicked;
    std::function<void(bool)> onTierAdvancedClicked;

    std::function<void(int, bool)> onSectionExpansionChanged;

    std::function<void()> onTargetFrameChangeClicked;

    std::function<void(int)> onCycleSelected;

    std::function<void(const std::vector<int> &)> onBoundariesChanged;

    std::function<void()> onRemoveSelectedClicked;

    std::function<void()> onSnapToZeroCrossingClicked;

    std::function<void(int cycleIndex, bool isGood)> onSetCycleQualityClicked;
    std::function<void(int cycleIndex, const std::string &notes)> onCycleNotesChanged;

    std::function<void()> onUndoClicked;
    std::function<void()> onRedoClicked;
    std::function<void()> onBoundaryDragEnded;

    void setDetectMode(int modeId);
    void setMinCycleLength(double value);
    void setMaxCycleLength(double value);
    void setCycleTolerance(double value);
    void setZcHysteresis(double value);
    void setZcMode(int modeId);
    void setAdaptiveTolerance(bool enabled);
    void setConsensusThreshold(double value);
    void setMinCycleRms(double value);
    void setMaxBoundaryOffset(double value);
    void setMaxCyclesModeC(double value);
    void setEnableSpectral(bool enabled);

    void setSelectionStrategy(int strategyId);
    void setBalanceBy(int axisId);
    void setNumBins(int numBins);
    void setSimilarityLimit(double value);
    void setSeed(const std::string &text);
    void setUnbounded(bool enabled);
    void setChainLimit(int chainLimit);
    void setMinConfidence(const std::string &text);
    void setCentroidRange(const std::string &text);
    void setF0Range(const std::string &text);

    void setPreviewGain(double gainDb);
    void setPreviewMute(bool muted);
    void setRuntimePresetItems(const std::vector<std::pair<int, std::string>> &presets, int selectedId);
    [[nodiscard]] std::string runtimePresetName() const;
    void setPresetState(const std::string &text, bool modified);
    [[nodiscard]] bool presetModified() const noexcept { return presetModified_; }

    void setTier(SettingsTier tier);

    void setSectionExpanded(int sectionIndex, bool expanded);

    void setStatus(const std::string &status, bool multiline);
    void setTargetFrameInfo(const std::string &info);

    [[nodiscard]] int selectedCycleIndex() const noexcept { return cycleGrid_.selectedCycleIndex(); }

    void setOperationStatus(const std::string &status);
    void showConfirmationDialog(const std::string &message, std::function<void(bool)> callback);

    void setCycleQuality(int cycleIndex, bool isGood);
    void setCycleNotes(int cycleIndex, const std::string &notes);
    void setSelectedCycleSpan(int cycleIndex, std::int64_t startSample, std::int64_t endSample, int sampleRate);
    void setManualOperationsEnabled(bool enabled);

    void setUndoRedoEnabled(bool canUndo, bool canRedo);

    void setAdvancedControlsVisible(bool visible);

    FrameViewComponent &detectFrameView() { return detectFrameView_; }

    juce::Label &detectStatus() { return detectStatus_; }
    juce::TextButton &analyzeButton() { return analyzeButton_; }
    juce::ToggleButton &boundaryEditToggle() { return boundaryEditToggle_; }
    juce::ToggleButton &boundarySnapZeroCrossingToggle() { return boundarySnapZeroCrossingToggle_; }
    juce::TextButton &reextractButton() { return reextractButton_; }
    juce::TextButton &resetBoundariesButton() { return resetBoundariesButton_; }
    juce::ComboBox &detectModeBox() { return detectModeBox_; }
    juce::Slider &detectMinCycleLengthSlider() { return detectMinCycleLengthSlider_; }
    juce::Slider &detectMaxCycleLengthSlider() { return detectMaxCycleLengthSlider_; }
    juce::Slider &detectCycleToleranceSlider() { return detectCycleToleranceSlider_; }
    juce::Slider &detectZcHysteresisSlider() { return detectZcHysteresisSlider_; }
    juce::ComboBox &detectZcModeBox() { return detectZcModeBox_; }
    juce::ToggleButton &detectAdaptiveToleranceToggle() { return detectAdaptiveToleranceToggle_; }
    juce::Slider &detectConsensusThresholdSlider() { return detectConsensusThresholdSlider_; }
    juce::Slider &detectMinCycleRmsSlider() { return detectMinCycleRmsSlider_; }
    juce::Slider &detectMaxBoundaryOffsetSlider() { return detectMaxBoundaryOffsetSlider_; }
    juce::Slider &detectMaxCyclesModeCSlider() { return detectMaxCyclesModeCSlider_; }
    juce::ToggleButton &detectEnableSpectralToggle() { return detectEnableSpectralToggle_; }
    juce::ComboBox &selectionStrategyBox() { return selectionStrategyBox_; }
    juce::ComboBox &selectionBalanceByBox() { return selectionBalanceByBox_; }
    juce::ComboBox &selectionNumBinsBox() { return selectionNumBinsBox_; }
    juce::Slider &selectionSimilarityLimitBasicSlider() { return selectionSimilarityLimitBasicSlider_; }
    juce::Slider &selectionSimilarityLimitSlider() { return selectionSimilarityLimitSlider_; }
    juce::TextEditor &selectionSeedEditor() { return selectionSeedEditor_; }
    juce::TextEditor &selectionMinConfidenceEditor() { return selectionMinConfidenceEditor_; }
    juce::TextEditor &selectionCentroidRangeEditor() { return selectionCentroidRangeEditor_; }
    juce::TextEditor &selectionF0RangeEditor() { return selectionF0RangeEditor_; }
    juce::ToggleButton &selectionUnboundedToggle() { return selectionUnboundedToggle_; }
    juce::ComboBox &selectionChainLimitBox() { return selectionChainLimitBox_; }
    juce::ComboBox &runtimePresetBox() { return runtimePresetBox_; }
    juce::TextButton &applyRuntimePresetButton() { return applyRuntimePresetButton_; }
    juce::TextButton &saveRuntimePresetButton() { return saveRuntimePresetButton_; }
    juce::TextButton &deleteRuntimePresetButton() { return deleteRuntimePresetButton_; }
    juce::TextButton &duplicateRuntimePresetButton() { return duplicateRuntimePresetButton_; }
    juce::TextButton &renameRuntimePresetButton() { return renameRuntimePresetButton_; }
    juce::TextButton &resetRuntimePresetButton() { return resetRuntimePresetButton_; }
    juce::Label &presetStateLabel() { return presetStateLabel_; }
    juce::Label &operationStatusLabel() { return operationStatusLabel_; }
    juce::TextButton &resetDetectionButton() { return resetDetectionButton_; }
    juce::TextButton &resetSelectionButton() { return resetSelectionButton_; }
    juce::Label &detectSharedSettingsHint() { return detectSharedSettingsHint_; }
    juce::Label &detectAdvancedTierHint() { return detectAdvancedTierHint_; }
    juce::Label &detectTargetFrameInfo() { return detectTargetFrameInfo_; }
    juce::TextButton &detectTargetFrameChangeButton() { return detectTargetFrameChangeButton_; }
    juce::TextButton &autoPickButton() { return autoPickButton_; }
    juce::TextButton &repickButton() { return repickButton_; }
    juce::TextButton &generateChainSetButton() { return generateChainSetButton_; }
    juce::TextButton &previewButton() { return previewButton_; }
    juce::Slider &previewGainSlider() { return previewGainSlider_; }
    juce::ToggleButton &previewMuteToggle() { return previewMuteToggle_; }
    CycleGrid &cycleGrid() { return cycleGrid_; }
    juce::TextButton &undoButton() { return undoButton_; }
    juce::TextButton &redoButton() { return redoButton_; }
    juce::TextButton &detectTierBasicButton() { return detectTierBasicButton_; }
    juce::TextButton &detectTierAdvancedButton() { return detectTierAdvancedButton_; }
    juce::Viewport *advancedSettingsViewport() { return advancedSettingsViewport_.get(); }
    juce::Component *advancedSettingsContent() { return advancedSettingsContent_.get(); }
    juce::TextButton &sectionButton(int sectionIndex) { return sectionButtons_.at(static_cast<size_t>(sectionIndex)); }

    void resized() override;
    void paint(juce::Graphics &g) override;

private:

    juce::Label detectStatus_;
    bool detectStatusMultiline_{false};
    juce::Label detectSharedSettingsHint_;
    juce::Label detectAdvancedTierHint_;
    juce::Label detectTargetFrameInfo_;

    juce::TextButton analyzeButton_{"Analyze"};
    juce::TextButton reextractButton_{"Re-Extract"};
    juce::TextButton resetBoundariesButton_{"Reset Boundaries"};
    juce::TextButton autoPickButton_{"Auto-Pick"};
    juce::TextButton repickButton_{"Re-Pick"};
    juce::TextButton generateChainSetButton_{"Generate Chain Set"};
    juce::TextButton previewButton_{"Preview"};
    juce::TextButton detectTargetFrameChangeButton_{"[change]"};

    juce::ToggleButton boundaryEditToggle_{"Edit Boundaries"};
    juce::ToggleButton boundarySnapZeroCrossingToggle_{"Snap Drag To Zero-Crossing"};

    juce::ComboBox detectModeBox_;
    juce::Label minCycleLengthCaption_{{}, "Shortest cycle"};
    juce::Label maxCycleLengthCaption_{{}, "Longest cycle"};
    juce::Label cycleToleranceCaption_{{}, "Length tolerance"};
    juce::Label similarityLimitCaption_{{}, "Similarity limit"};
    juce::Slider detectMinCycleLengthSlider_;
    juce::Slider detectMaxCycleLengthSlider_;
    juce::Slider detectCycleToleranceSlider_;
    juce::Slider detectZcHysteresisSlider_;
    juce::ComboBox detectZcModeBox_;
    juce::ToggleButton detectAdaptiveToleranceToggle_{"Adaptive tolerance"};
    juce::Slider detectConsensusThresholdSlider_;
    juce::Slider detectMinCycleRmsSlider_;
    juce::Slider detectMaxBoundaryOffsetSlider_;
    juce::Slider detectMaxCyclesModeCSlider_;
    juce::ToggleButton detectEnableSpectralToggle_{"Enable spectral method"};

    juce::ComboBox selectionStrategyBox_;
    juce::ComboBox selectionBalanceByBox_;
    juce::ComboBox selectionNumBinsBox_;
    juce::Slider selectionSimilarityLimitBasicSlider_;
    juce::Slider selectionSimilarityLimitSlider_;
    juce::TextEditor selectionSeedEditor_;
    juce::ToggleButton selectionUnboundedToggle_{"Unbounded chain set"};
    juce::ComboBox selectionChainLimitBox_;
    juce::TextEditor selectionMinConfidenceEditor_;
    juce::TextEditor selectionCentroidRangeEditor_;
    juce::TextEditor selectionF0RangeEditor_;

    juce::ComboBox runtimePresetBox_;
    juce::TextButton applyRuntimePresetButton_{"Apply Preset"};
    juce::TextButton saveRuntimePresetButton_{"Save Preset"};
    juce::TextButton deleteRuntimePresetButton_{"Delete Preset"};
    juce::TextButton duplicateRuntimePresetButton_{"Duplicate Preset"};
    juce::TextButton renameRuntimePresetButton_{"Rename Preset"};
    juce::TextButton resetRuntimePresetButton_{"Reset Preset"};
    juce::Label presetStateLabel_;
    bool presetModified_{false};
    juce::TextButton resetDetectionButton_{"Reset Detection"};
    juce::TextButton resetSelectionButton_{"Reset Selection"};

    juce::Slider previewGainSlider_;
    juce::ToggleButton previewMuteToggle_{"Mute"};

    juce::TextButton detectTierBasicButton_{"Basic"};
    juce::TextButton detectTierAdvancedButton_{"Advanced"};

    std::array<juce::TextButton, kDetectSectionCount> sectionButtons_;
    std::array<juce::Label, kDetectSectionCount> sectionDescriptions_;

    juce::Label zcHysteresisCaption_{{}, "ZC hysteresis"};
    juce::Label zcModeCaption_{{}, "ZC direction"};
    juce::Label consensusThresholdCaption_{{}, "Agreement"};
    juce::Label minCycleRmsCaption_{{}, "Min level (RMS)"};
    juce::Label maxBoundaryOffsetCaption_{{}, "Max edge offset"};
    juce::Label maxCyclesModeCCaption_{{}, "All SCW limit"};
    juce::Label balanceByCaption_{{}, "Balance by"};
    juce::Label numBinsCaption_{{}, "Bins"};
    juce::Label advancedSimilarityLimitCaption_{{}, "Similarity limit"};
    juce::Label seedCaption_{{}, "Seed"};
    juce::Label minConfidenceCaption_{{}, "Min confidence"};
    juce::Label centroidRangeCaption_{{}, "Centroid (Hz)"};
    juce::Label f0RangeCaption_{{}, "F0 (Hz)"};
    juce::Label chainLimitCaption_{{}, "Chain limit"};

    std::unique_ptr<juce::Viewport> advancedSettingsViewport_;
    std::unique_ptr<juce::Component> advancedSettingsContent_;

    CycleGrid cycleGrid_;
    FrameViewComponent detectFrameView_;

    juce::TextButton removeSelectedButton_{"Remove Selected"};

    juce::TextButton snapToZeroCrossingButton_{"Snap to ZC"};

    juce::ToggleButton markGoodToggle_{"Mark Good"};
    juce::ToggleButton markBadToggle_{"Mark Bad"};
    juce::TextEditor cycleNotesEditor_;
    juce::Label boundaryReadout_;

    juce::TextButton undoButton_{"Undo"};
    juce::TextButton redoButton_{"Redo"};

    juce::Label operationStatusLabel_;

    int selectedCycleIndex_{-1};
    std::int64_t selectedCycleStartSample_{0};
    std::int64_t selectedCycleEndSample_{0};
    float selectedCycleSampleRate_{0.0f};
    int cycleNotesEditCycleIndex_{-1};
    bool cycleNotesEditPending_{false};
    bool manualOperationsEnabled_{true};
    bool canUndo_{false};
    bool canRedo_{false};

    static constexpr int kFrameViewHeight = 180;
    static constexpr int kSectionGap = 8;
    static constexpr int kSliderTextBoxWidth = 64;
    static constexpr int kSliderTextBoxHeight = 20;
    static constexpr float kSectionDescriptionFontHeight = 13.0f;
    static constexpr int kSectionDescriptionHeight = 32;
    static constexpr int kTierButtonWidth = 80;
    static constexpr int kCompactButtonWidth = 90;
    static constexpr int kBoundaryEditToggleWidth = 160;
    static constexpr int kBoundarySnapToggleWidth = 190;
    static constexpr int kDetectTierRadioGroupId = 1;
    static constexpr int kCycleQualityRadioGroupId = 2;

    void setupWidgets();
    void setupDetectionControls();
    void setupSelectionControls();
    void setupPresetAndResetControls();
    void setupActionButtons();
    void setupPreviewControls();
    void setupTierControls();
    void setupSectionButtons();
    void setupAdvancedViewport();
    void setupAdvancedCaptions();
    void layoutAdvancedSettingsContent();
    void setupManualOperationWidgets();
    void wireInternalSignals();
    void refreshSelectedCycleReadout();
    void updateManualOperationAvailability();
    void commitCycleNotes();
};

}

#endif
