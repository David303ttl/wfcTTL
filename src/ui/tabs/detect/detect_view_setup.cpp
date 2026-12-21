// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include <memory>

#include "core/constants.h"
#include "ui/helpers/ui_setup_helpers.h"
#include "ui/main-panel_ui_ids.h"
#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

namespace panel_ids = david303ttl::wfcTTL::ui::panel_ids;
namespace ui_helpers = david303ttl::wfcTTL::ui::helpers;

using ui_helpers::ComboBoxSetup;
using ui_helpers::ComboItem;
using ui_helpers::SliderSetup;
using ui_helpers::UiSetupHelpers;

using detail::sectionHeaderLabel;

namespace {
constexpr double kIntegerSliderStep = 1.0;
constexpr double kToleranceSliderStep = 0.01;
constexpr double kPreviewGainSliderStep = 0.5;
constexpr int kAdvancedSettingsViewportScrollBarThickness = 10;
}

void DetectView::setupWidgets()
{
    addAndMakeVisible(detectStatus_);
    addAndMakeVisible(analyzeButton_);
    addAndMakeVisible(boundaryEditToggle_);
    addAndMakeVisible(boundarySnapZeroCrossingToggle_);
    addAndMakeVisible(reextractButton_);
    addAndMakeVisible(resetBoundariesButton_);
    addAndMakeVisible(detectModeBox_);
    for (auto *caption : {&minCycleLengthCaption_, &maxCycleLengthCaption_, &cycleToleranceCaption_,
                          &similarityLimitCaption_})
        addAndMakeVisible(*caption);
    addAndMakeVisible(detectMinCycleLengthSlider_);
    addAndMakeVisible(detectMaxCycleLengthSlider_);
    addAndMakeVisible(detectCycleToleranceSlider_);
    addAndMakeVisible(detectSharedSettingsHint_);
    addAndMakeVisible(detectTargetFrameInfo_);
    addAndMakeVisible(detectTargetFrameChangeButton_);
    addAndMakeVisible(detectAdvancedTierHint_);
    detectAdvancedTierHint_.setJustificationType(juce::Justification::topLeft);
    detectAdvancedTierHint_.setMinimumHorizontalScale(1.0f);
    addAndMakeVisible(autoPickButton_);
    addAndMakeVisible(selectionSimilarityLimitBasicSlider_);
    addAndMakeVisible(repickButton_);
    addAndMakeVisible(generateChainSetButton_);
    addAndMakeVisible(previewButton_);
    addAndMakeVisible(previewGainSlider_);
    addAndMakeVisible(previewMuteToggle_);
    addAndMakeVisible(cycleGrid_);
    addAndMakeVisible(detectFrameView_);

    addAndMakeVisible(detectTierBasicButton_);
    addAndMakeVisible(detectTierAdvancedButton_);

    addAndMakeVisible(resetDetectionButton_);
    addAndMakeVisible(resetSelectionButton_);

    addAndMakeVisible(selectionStrategyBox_);

    setupDetectionControls();
    setupSelectionControls();
    setupPresetAndResetControls();
    setupActionButtons();
    setupPreviewControls();
    setupTierControls();
    setupSectionButtons();
    setupAdvancedViewport();
    setupAdvancedCaptions();
    setupManualOperationWidgets();
}

void DetectView::setupDetectionControls()
{
    UiSetupHelpers::configureComboBox(detectModeBox_,
                                      {ComboItem{"Analysis", panel_ids::kDetectModeAnalysisItemId},
                                       ComboItem{"SCW Library", panel_ids::kDetectModeScwLibraryItemId},
                                       ComboItem{"All SCW", panel_ids::kDetectModeAllScwItemId}},
                                      ComboBoxSetup{.selectedId = panel_ids::kDetectModeAnalysisItemId,
                                                    .name = "mode",
                                                    .tooltip = "Detection mode (mode).",
                                                    .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureSlider(
        detectMinCycleLengthSlider_,
        SliderSetup{.minValue = core::constants::kDetectionMinCycleLengthMin,
                    .maxValue = core::constants::kDetectionMinCycleLengthMax,
                    .stepValue = kIntegerSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "minCycleLength",
                    .tooltip = "Shortest cycle, in samples at 48 kHz; scaled to the output device rate (minCycleLength).",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureSlider(
        detectMaxCycleLengthSlider_,
        SliderSetup{.minValue = core::constants::kDetectionMaxCycleLengthMin,
                    .maxValue = core::constants::kDetectionMaxCycleLengthMax,
                    .stepValue = kIntegerSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "maxCycleLength",
                    .tooltip = "Longest cycle, in samples at 48 kHz; scaled to the output device rate (maxCycleLength).",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureSlider(
        detectCycleToleranceSlider_,
        SliderSetup{.minValue = core::constants::kDetectionCycleLengthToleranceMin,
                    .maxValue = core::constants::kDetectionCycleLengthToleranceMax,
                    .stepValue = kToleranceSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "cycleLengthTolerance",
                    .tooltip = "Allowed period variation. 0.00 requires exact agreement and can reject all frames.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureSlider(
        detectZcHysteresisSlider_,
        SliderSetup{.minValue = core::constants::kDetectionZcHysteresisRatioMin,
                    .maxValue = core::constants::kDetectionZcHysteresisRatioMax,
                    .stepValue = kToleranceSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "zcHysteresisRatio",
                    .tooltip = "Ignores zero crossings caused by small noise wiggles. Raise it for noisy or hissy sources; "
                               "0 counts every crossing.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = false});

    UiSetupHelpers::configureComboBox(
        detectZcModeBox_,
        {ComboItem{"Auto", panel_ids::kDetectionZcModeAutoItemId},
         ComboItem{"Pos", panel_ids::kDetectionZcModePosItemId},
         ComboItem{"Neg", panel_ids::kDetectionZcModeNegItemId}},
        ComboBoxSetup{.selectedId = panel_ids::kDetectionZcModeAutoItemId,
                      .name = "zcMode",
                      .tooltip = "Which zero crossing starts a cycle: Auto chooses, Pos uses rising edges, Neg uses falling edges.",
                      .scrollWheelEnabled = false});

    detectAdaptiveToleranceToggle_.setName("adaptiveTolerance");
    detectAdaptiveToleranceToggle_.setTooltip("Widens the length tolerance automatically when the pitch drifts, for example with vibrato.");

    UiSetupHelpers::configureSlider(
        detectConsensusThresholdSlider_,
        SliderSetup{.minValue = core::constants::kDetectionConsensusThresholdMin,
                    .maxValue = core::constants::kDetectionConsensusThresholdMax,
                    .stepValue = kToleranceSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "consensusThreshold",
                    .tooltip = "How strongly the pitch detectors must agree before a section counts as pitched. Lower it when few "
                               "cycles are found; raise it to reject unstable sections.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = false});

    UiSetupHelpers::configureSlider(
        detectMinCycleRmsSlider_,
        SliderSetup{.minValue = core::constants::kDetectionMinCycleRmsMin,
                    .maxValue = core::constants::kDetectionMinCycleRmsMax,
                    .stepValue = kToleranceSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "minCycleRms",
                    .tooltip = "Cycles quieter than this level are rejected. Lower it for quiet sources.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = false});

    UiSetupHelpers::configureSlider(
        detectMaxBoundaryOffsetSlider_,
        SliderSetup{.minValue = core::constants::kDetectionMaxBoundaryOffsetMin,
                    .maxValue = core::constants::kDetectionMaxBoundaryOffsetMax,
                    .stepValue = kToleranceSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "maxBoundaryOffset",
                    .tooltip = "Largest amplitude allowed at a cycle's start point. Lower values give cleaner loops but reject "
                               "more cycles.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = false});

    UiSetupHelpers::configureSlider(
        detectMaxCyclesModeCSlider_,
        SliderSetup{.minValue = core::constants::kDetectionMaxCyclesModeCMin,
                    .maxValue = core::constants::kDetectionMaxCyclesModeCMax,
                    .stepValue = kIntegerSliderStep,
                    .textBoxWidth = kSliderTextBoxWidth,
                    .textBoxHeight = kSliderTextBoxHeight,
                    .name = "maxCyclesModeC",
                    .tooltip = "Most cycles kept in All SCW mode. Cycles past the limit are dropped.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = false});

    detectEnableSpectralToggle_.setName("enableSpectral");
    detectEnableSpectralToggle_.setTooltip("Adds a spectral pitch detector to the vote. More reliable on complex tones; off is faster.");
}

void DetectView::setupSelectionControls()
{
    UiSetupHelpers::configureComboBox(
        selectionStrategyBox_,
        {ComboItem{"Threshold Unique", panel_ids::kSelectionStrategyThresholdUniqueItemId},
         ComboItem{"Max-Min", panel_ids::kSelectionStrategyMaxMinItemId}},
        ComboBoxSetup{.selectedId = panel_ids::kSelectionStrategyThresholdUniqueItemId,
                      .name = nullptr,
                      .tooltip = "Selection strategy used by Auto-Pick/Re-Pick/Generate Chain Set.",
                      .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureComboBox(
        selectionBalanceByBox_,
        {ComboItem{"Spectral centroid", panel_ids::kSelectionBalanceBySpectralCentroidItemId},
         ComboItem{"F0", panel_ids::kSelectionBalanceByF0ItemId},
         ComboItem{"Odd/Even", panel_ids::kSelectionBalanceByOddEvenItemId},
         ComboItem{"Hybrid", panel_ids::kSelectionBalanceByHybridItemId}},
        ComboBoxSetup{.selectedId = panel_ids::kSelectionBalanceBySpectralCentroidItemId,
                      .name = nullptr,
                      .tooltip = "Sound feature Auto-Pick spreads its picks across: brightness (centroid), pitch (F0), "
                                 "odd/even harmonic balance, or a mix of them.",
                      .scrollWheelEnabled = false});

    UiSetupHelpers::configureIntegerComboBox(
        selectionNumBinsBox_, core::constants::kSelectionNumBinsOptions,
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Number of groups the balance feature is split into. More bins give a more even spread. "
                                 "Shared with Export.",
                      .scrollWheelEnabled = false});

    UiSetupHelpers::configureIntegerComboBox(
        selectionChainLimitBox_, core::constants::kSelectionChainLimitOptions,
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Most chains an unbounded Generate Chain Set builds.",
                      .scrollWheelEnabled = false});

    for (auto *slider : {&selectionSimilarityLimitBasicSlider_, &selectionSimilarityLimitSlider_})
    {
        UiSetupHelpers::configureSlider(
            *slider,
            SliderSetup{.minValue = core::constants::kSelectionSimilarityLimitMin,
                        .maxValue = core::constants::kSelectionSimilarityLimitMax,
                        .stepValue = kToleranceSliderStep,
                        .textBoxWidth = kSliderTextBoxWidth,
                        .textBoxHeight = kSliderTextBoxHeight,
                        .name = "similarityLimit",
                        .tooltip = "Threshold Unique compares shapes across phase shifts. Lower limits keep fewer cycles. "
                                   "1.00 allows any.",
                        .sliderStyle = juce::Slider::LinearHorizontal,
                        .textBoxPosition = juce::Slider::TextBoxRight,
                        .textBoxEditable = false,
                        .scrollWheelEnabled = false});
    }

    selectionSeedEditor_.setMultiLine(false);
    selectionSeedEditor_.setTextToShowWhenEmpty("e.g. 1", juce::Colours::grey);
    selectionSeedEditor_.setTooltip("Sets the pick order: the same seed gives the same picks. Re-Pick raises it by one.");

    selectionMinConfidenceEditor_.setMultiLine(false);
    selectionMinConfidenceEditor_.setTextToShowWhenEmpty("off (0 to 1)", juce::Colours::grey);
    selectionMinConfidenceEditor_.setTooltip("Drops cycles whose detection confidence is below this value (0 to 1). Blank keeps all.");

    selectionCentroidRangeEditor_.setMultiLine(false);
    selectionCentroidRangeEditor_.setTextToShowWhenEmpty("off (e.g. 200,4000)", juce::Colours::grey);
    selectionCentroidRangeEditor_.setTooltip("Keeps only cycles whose brightness (spectral centroid) is in this range, as min,max in Hz. "
                                           "Blank keeps all.");

    selectionF0RangeEditor_.setMultiLine(false);
    selectionF0RangeEditor_.setTextToShowWhenEmpty("off (e.g. 40,2000)", juce::Colours::grey);
    selectionF0RangeEditor_.setTooltip("Keeps only cycles whose pitch is in this range, as min,max in Hz. Blank keeps all.");

    selectionUnboundedToggle_.setTooltip(
        "Generate Chain Set builds as many full chains as the picks fill, up to the chain limit, and fills no "
        "shortfall.");
}

void DetectView::setupPresetAndResetControls()
{
    runtimePresetBox_.clear(juce::dontSendNotification);
    runtimePresetBox_.setTooltip("Built-in and user presets. Type a name to save, duplicate or rename.");
    runtimePresetBox_.setScrollWheelEnabled(false);
    runtimePresetBox_.setEditableText(true);

    applyRuntimePresetButton_.setTooltip("Apply selected runtime preset.");
    saveRuntimePresetButton_.setTooltip("Save current settings as a user preset.");
    deleteRuntimePresetButton_.setTooltip("Delete selected user preset.");
    duplicateRuntimePresetButton_.setTooltip("Copy the selected preset under the name typed in the preset box.");
    renameRuntimePresetButton_.setTooltip("Rename the selected user preset to the name typed in the preset box.");
    resetRuntimePresetButton_.setTooltip(
        "Discard changes and restore the values of the applied preset. Built-in presets return to their factory values.");
    resetRuntimePresetButton_.setEnabled(false);
    presetStateLabel_.setJustificationType(juce::Justification::centredLeft);
    resetDetectionButton_.setTooltip("Restore detection settings to defaults.");
    resetSelectionButton_.setTooltip("Restore selection settings to defaults.");
}

void DetectView::setupActionButtons()
{
    analyzeButton_.setTooltip("Run cycle detection for the active source.");
    boundaryEditToggle_.setTooltip("Enable source-space boundary editing on the waveform.");
    boundarySnapZeroCrossingToggle_.setTooltip(
        juce::String("When enabled, dragged boundaries snap within ") +
        juce::String(kBoundarySnapSearchRadiusSamples) + " samples of a zero-crossing.");
    reextractButton_.setTooltip("Rebuild cycles/features from edited boundaries.");
    resetBoundariesButton_.setTooltip("Restore auto-detected boundaries and clear manual edits.");
    autoPickButton_.setTooltip("Build a chain from the cycles in the grid.");
    repickButton_.setTooltip("Generate an alternative selection.");
    generateChainSetButton_.setTooltip("Generate a chained set for export.");
    previewButton_.setTooltip("Preview currently focused cycle.");
    detectTargetFrameInfo_.setTooltip("Shared target frame count.");
    detectTargetFrameChangeButton_.setTooltip("Change shared target frame count.");
    detectSharedSettingsHint_.setTooltip(
        "Cycles per chain is shared across Detect and Export.");
}

void DetectView::setupPreviewControls()
{
    UiSetupHelpers::configureSlider(
        previewGainSlider_,
        SliderSetup{.minValue = core::constants::kPreviewGainMinDb,
                    .maxValue = core::constants::kPreviewGainMaxDb,
                    .stepValue = kPreviewGainSliderStep,
                    .textBoxWidth = core::constants::kUiPreviewGainTextBoxWidth,
                    .textBoxHeight = core::constants::kUiPreviewGainTextBoxHeight,
                    .name = nullptr,
                    .tooltip = "Preview gain in dB.",
                    .sliderStyle = juce::Slider::LinearHorizontal,
                    .textBoxPosition = juce::Slider::TextBoxRight,
                    .textBoxEditable = false,
                    .scrollWheelEnabled = std::nullopt});
    previewMuteToggle_.setTooltip("Mute preview output.");
}

void DetectView::setupTierControls()
{
    detectTierBasicButton_.setTooltip("Show basic detection settings.");
    detectTierAdvancedButton_.setTooltip("Show advanced detection settings.");
    detectTierBasicButton_.setClickingTogglesState(true);
    detectTierAdvancedButton_.setClickingTogglesState(true);
    detectTierBasicButton_.setRadioGroupId(kDetectTierRadioGroupId, juce::dontSendNotification);
    detectTierAdvancedButton_.setRadioGroupId(kDetectTierRadioGroupId, juce::dontSendNotification);
    detectTierBasicButton_.setToggleState(true, juce::dontSendNotification);
}

void DetectView::setupSectionButtons()
{
    for (int index = 0; index < kDetectSectionCount; ++index)
    {
        auto &button = sectionButtons_[static_cast<size_t>(index)];
        button.setButtonText(sectionHeaderLabel(detail::kSectionTitles[static_cast<size_t>(index)], false));
        button.setTooltip(detail::kSectionDescriptions[static_cast<size_t>(index)]);
        button.setClickingTogglesState(true);
        button.setToggleState(false, juce::dontSendNotification);

        auto &description = sectionDescriptions_[static_cast<size_t>(index)];
        description.setText(detail::kSectionDescriptions[static_cast<size_t>(index)], juce::dontSendNotification);
        description.setFont(juce::FontOptions(kSectionDescriptionFontHeight));
        description.setColour(juce::Label::textColourId, juce::Colours::grey);
        description.setJustificationType(juce::Justification::topLeft);
        description.setMinimumHorizontalScale(1.0f);
    }
}

void DetectView::setupAdvancedCaptions()
{
    const auto pair = [this](juce::Label &caption, juce::SettableTooltipClient &control) {
        caption.setTooltip(control.getTooltip());
        caption.setJustificationType(juce::Justification::centredLeft);
        caption.setMinimumHorizontalScale(1.0f);
        advancedSettingsContent_->addAndMakeVisible(caption);
    };
    pair(zcHysteresisCaption_, detectZcHysteresisSlider_);
    pair(zcModeCaption_, detectZcModeBox_);
    pair(consensusThresholdCaption_, detectConsensusThresholdSlider_);
    pair(minCycleRmsCaption_, detectMinCycleRmsSlider_);
    pair(maxBoundaryOffsetCaption_, detectMaxBoundaryOffsetSlider_);
    pair(maxCyclesModeCCaption_, detectMaxCyclesModeCSlider_);
    pair(balanceByCaption_, selectionBalanceByBox_);
    pair(numBinsCaption_, selectionNumBinsBox_);
    pair(advancedSimilarityLimitCaption_, selectionSimilarityLimitSlider_);
    pair(seedCaption_, selectionSeedEditor_);
    pair(minConfidenceCaption_, selectionMinConfidenceEditor_);
    pair(centroidRangeCaption_, selectionCentroidRangeEditor_);
    pair(f0RangeCaption_, selectionF0RangeEditor_);
    pair(chainLimitCaption_, selectionChainLimitBox_);
    for (auto &description : sectionDescriptions_)
        advancedSettingsContent_->addChildComponent(description);
}

void DetectView::setupAdvancedViewport()
{
    advancedSettingsViewport_ = std::make_unique<juce::Viewport>();
    advancedSettingsContent_ = std::make_unique<juce::Component>();
    advancedSettingsViewport_->setViewedComponent(advancedSettingsContent_.get(), false);
    advancedSettingsViewport_->setScrollBarsShown(true, false);
    advancedSettingsViewport_->setScrollBarThickness(kAdvancedSettingsViewportScrollBarThickness);

    for (auto &button : sectionButtons_)
        advancedSettingsContent_->addAndMakeVisible(button);

    advancedSettingsContent_->addAndMakeVisible(detectZcHysteresisSlider_);
    advancedSettingsContent_->addAndMakeVisible(detectZcModeBox_);
    advancedSettingsContent_->addAndMakeVisible(detectAdaptiveToleranceToggle_);
    advancedSettingsContent_->addAndMakeVisible(detectConsensusThresholdSlider_);
    advancedSettingsContent_->addAndMakeVisible(detectMinCycleRmsSlider_);
    advancedSettingsContent_->addAndMakeVisible(detectMaxBoundaryOffsetSlider_);
    advancedSettingsContent_->addAndMakeVisible(detectMaxCyclesModeCSlider_);
    advancedSettingsContent_->addAndMakeVisible(detectEnableSpectralToggle_);
    advancedSettingsContent_->addAndMakeVisible(selectionBalanceByBox_);
    advancedSettingsContent_->addAndMakeVisible(selectionNumBinsBox_);
    advancedSettingsContent_->addAndMakeVisible(selectionSimilarityLimitSlider_);
    advancedSettingsContent_->addAndMakeVisible(selectionSeedEditor_);
    advancedSettingsContent_->addAndMakeVisible(selectionUnboundedToggle_);
    advancedSettingsContent_->addAndMakeVisible(selectionChainLimitBox_);
    advancedSettingsContent_->addAndMakeVisible(selectionMinConfidenceEditor_);
    advancedSettingsContent_->addAndMakeVisible(selectionCentroidRangeEditor_);
    advancedSettingsContent_->addAndMakeVisible(selectionF0RangeEditor_);
    advancedSettingsContent_->addAndMakeVisible(runtimePresetBox_);
    advancedSettingsContent_->addAndMakeVisible(applyRuntimePresetButton_);
    advancedSettingsContent_->addAndMakeVisible(saveRuntimePresetButton_);
    advancedSettingsContent_->addAndMakeVisible(duplicateRuntimePresetButton_);
    advancedSettingsContent_->addAndMakeVisible(renameRuntimePresetButton_);
    advancedSettingsContent_->addAndMakeVisible(resetRuntimePresetButton_);
    advancedSettingsContent_->addAndMakeVisible(presetStateLabel_);
    advancedSettingsContent_->addAndMakeVisible(deleteRuntimePresetButton_);
}

void DetectView::setupManualOperationWidgets()
{
    addAndMakeVisible(removeSelectedButton_);
    removeSelectedButton_.setTooltip("Remove the selected cycle(s).");
    removeSelectedButton_.onClick = [this]()
    {
        if (onRemoveSelectedClicked)
        {
            onRemoveSelectedClicked();
        }
    };

    addAndMakeVisible(snapToZeroCrossingButton_);
    snapToZeroCrossingButton_.setTooltip(
        juce::String("Snap the selected cycle boundaries within ") +
        juce::String(kBoundarySnapSearchRadiusSamples) + " samples of a zero-crossing.");
    snapToZeroCrossingButton_.onClick = [this]()
    {
        if (onSnapToZeroCrossingClicked)
        {
            onSnapToZeroCrossingClicked();
        }
    };

    addAndMakeVisible(markGoodToggle_);
    markGoodToggle_.setTooltip("Let Auto-Pick, Re-Pick and Generate Chain Set use this cycle.");
    markGoodToggle_.onClick = [this]()
    {
        if (onSetCycleQualityClicked)
        {
            const int selectedRow = selectedCycleIndex();
            if (selectedRow >= 0)
            {
                onSetCycleQualityClicked(selectedRow, markGoodToggle_.getToggleState());
            }
        }
    };

    addAndMakeVisible(markBadToggle_);
    markBadToggle_.setTooltip("Keep this cycle out of Auto-Pick, Re-Pick and Generate Chain Set.");
    markBadToggle_.onClick = [this]()
    {
        if (onSetCycleQualityClicked)
        {
            const int selectedRow = selectedCycleIndex();
            if (selectedRow >= 0)
            {
                onSetCycleQualityClicked(selectedRow, false);
            }
        }
    };

    addAndMakeVisible(cycleNotesEditor_);
    addAndMakeVisible(boundaryReadout_);
    cycleNotesEditor_.setMultiLine(false);
    cycleNotesEditor_.setReturnKeyStartsNewLine(false);
    cycleNotesEditor_.setTooltip("Add notes for this cycle.");
    cycleNotesEditor_.setTextToShowWhenEmpty("Cycle notes", juce::Colours::grey);
    cycleNotesEditor_.onTextChange = [this]() {
        if (!cycleNotesEditPending_)
        {
            cycleNotesEditCycleIndex_ = selectedCycleIndex();
            cycleNotesEditPending_ = cycleNotesEditCycleIndex_ >= 0;
        }
    };
    cycleNotesEditor_.onReturnKey = [this]() { commitCycleNotes(); };
    cycleNotesEditor_.onFocusLost = [this]() { commitCycleNotes(); };

    addAndMakeVisible(undoButton_);
    undoButton_.setTooltip("Undo the last manual operation.");
    undoButton_.setEnabled(false);
    undoButton_.onClick = [this]()
    {
        if (onUndoClicked)
        {
            onUndoClicked();
        }
    };

    addAndMakeVisible(redoButton_);
    redoButton_.setTooltip("Redo the last undone operation.");
    redoButton_.setEnabled(false);
    redoButton_.onClick = [this]()
    {
        if (onRedoClicked)
        {
            onRedoClicked();
        }
    };

    addAndMakeVisible(operationStatusLabel_);
    operationStatusLabel_.setText("", juce::dontSendNotification);
    boundaryReadout_.setText("Select a detected cycle", juce::dontSendNotification);
    boundaryReadout_.setJustificationType(juce::Justification::centredLeft);
    boundaryReadout_.setTooltip("Select a detected cycle to view its source boundaries.");

    markGoodToggle_.setRadioGroupId(kCycleQualityRadioGroupId, juce::dontSendNotification);
    markBadToggle_.setRadioGroupId(kCycleQualityRadioGroupId, juce::dontSendNotification);
    setManualOperationsEnabled(true);
}

}
