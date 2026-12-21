// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include <algorithm>
#include <utility>

#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

using detail::sectionHeaderLabel;

void DetectView::setDetectMode(int modeId)
{
    detectModeBox_.setSelectedId(modeId, juce::dontSendNotification);
}

void DetectView::setMinCycleLength(double value)
{
    detectMinCycleLengthSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setMaxCycleLength(double value)
{
    detectMaxCycleLengthSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setCycleTolerance(double value)
{
    detectCycleToleranceSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setZcHysteresis(double value)
{
    detectZcHysteresisSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setZcMode(int modeId)
{
    detectZcModeBox_.setSelectedId(modeId, juce::dontSendNotification);
}

void DetectView::setAdaptiveTolerance(bool enabled)
{
    detectAdaptiveToleranceToggle_.setToggleState(enabled, juce::dontSendNotification);
}

void DetectView::setConsensusThreshold(double value)
{
    detectConsensusThresholdSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setMinCycleRms(double value)
{
    detectMinCycleRmsSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setMaxBoundaryOffset(double value)
{
    detectMaxBoundaryOffsetSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setMaxCyclesModeC(double value)
{
    detectMaxCyclesModeCSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setEnableSpectral(bool enabled)
{
    detectEnableSpectralToggle_.setToggleState(enabled, juce::dontSendNotification);
}

void DetectView::setSelectionStrategy(int strategyId)
{
    selectionStrategyBox_.setSelectedId(strategyId, juce::dontSendNotification);
}

void DetectView::setBalanceBy(int axisId)
{
    selectionBalanceByBox_.setSelectedId(axisId, juce::dontSendNotification);
}

void DetectView::setNumBins(int numBins)
{
    selectionNumBinsBox_.setSelectedId(numBins, juce::dontSendNotification);
}

void DetectView::setSimilarityLimit(double value)
{
    selectionSimilarityLimitSlider_.setValue(value, juce::dontSendNotification);
    selectionSimilarityLimitBasicSlider_.setValue(value, juce::dontSendNotification);
}

void DetectView::setSeed(const std::string &text)
{
    if (!selectionSeedEditor_.hasKeyboardFocus(true))
    {
        selectionSeedEditor_.setText(juce::String(text), juce::dontSendNotification);
    }
}

void DetectView::setUnbounded(bool enabled)
{
    selectionUnboundedToggle_.setToggleState(enabled, juce::dontSendNotification);
}

void DetectView::setChainLimit(int chainLimit)
{
    selectionChainLimitBox_.setSelectedId(chainLimit, juce::dontSendNotification);
}

void DetectView::setMinConfidence(const std::string &text)
{
    if (!selectionMinConfidenceEditor_.hasKeyboardFocus(true))
    {
        selectionMinConfidenceEditor_.setText(juce::String(text), juce::dontSendNotification);
    }
}

void DetectView::setCentroidRange(const std::string &text)
{
    if (!selectionCentroidRangeEditor_.hasKeyboardFocus(true))
    {
        selectionCentroidRangeEditor_.setText(juce::String(text), juce::dontSendNotification);
    }
}

void DetectView::setF0Range(const std::string &text)
{
    if (!selectionF0RangeEditor_.hasKeyboardFocus(true))
    {
        selectionF0RangeEditor_.setText(juce::String(text), juce::dontSendNotification);
    }
}

void DetectView::setPreviewGain(double gainDb)
{
    previewGainSlider_.setValue(gainDb, juce::dontSendNotification);
}

void DetectView::setPreviewMute(bool muted)
{
    previewMuteToggle_.setToggleState(muted, juce::dontSendNotification);
}

void DetectView::setRuntimePresetItems(const std::vector<std::pair<int, std::string>> &presets, int selectedId)
{
    runtimePresetBox_.clear(juce::dontSendNotification);
    for (const auto &preset : presets)
    {
        runtimePresetBox_.addItem(preset.second, preset.first);
    }
    runtimePresetBox_.setSelectedId(selectedId, juce::dontSendNotification);
}

void DetectView::setPresetState(const std::string &text, const bool modified)
{
    presetModified_ = modified;
    presetStateLabel_.setText(text, juce::dontSendNotification);
    resetRuntimePresetButton_.setEnabled(modified && applyRuntimePresetButton_.isEnabled());
}

std::string DetectView::runtimePresetName() const
{
    return runtimePresetBox_.getText().trim().toStdString();
}

void DetectView::setTier(SettingsTier tier)
{
    const bool isBasic = (tier == SettingsTier::Basic);
    detectTierBasicButton_.setToggleState(isBasic, juce::dontSendNotification);
    detectTierAdvancedButton_.setToggleState(!isBasic, juce::dontSendNotification);
    setAdvancedControlsVisible(!isBasic);
}

void DetectView::setSectionExpanded(int sectionIndex, bool expanded)
{
    if (sectionIndex < 0 || sectionIndex >= kDetectSectionCount)
        return;

    auto &button = sectionButtons_[static_cast<size_t>(sectionIndex)];
    const auto label = sectionHeaderLabel(detail::kSectionTitles[static_cast<size_t>(sectionIndex)], expanded);
    if (button.getToggleState() == expanded && button.getButtonText() == label)
        return;
    button.setToggleState(expanded, juce::dontSendNotification);
    button.setButtonText(label);
    layoutAdvancedSettingsContent();
}

void DetectView::setStatus(const std::string &status, const bool multiline)
{
    const juce::String text(status);
    detectStatus_.setText(text, juce::dontSendNotification);
    detectStatus_.setTooltip(text);
    if (detectStatusMultiline_ != multiline)
    {
        detectStatusMultiline_ = multiline;
        resized();
    }
}

void DetectView::setTargetFrameInfo(const std::string &info)
{
    detectTargetFrameInfo_.setText(juce::String(info), juce::dontSendNotification);
}

void DetectView::setAdvancedControlsVisible(bool visible)
{
    if (visible)
    {
        addAndMakeVisible(advancedSettingsViewport_.get());
    }
    else
    {
        removeChildComponent(advancedSettingsViewport_.get());
    }
}

void DetectView::setOperationStatus(const std::string &status)
{
    operationStatusLabel_.setText(juce::String(status), juce::dontSendNotification);
}

void DetectView::showConfirmationDialog(const std::string &message, std::function<void(bool)> callback)
{
    juce::AlertWindow::showOkCancelBox(juce::AlertWindow::QuestionIcon,
                                       "Confirm",
                                       juce::String(message),
                                       "Yes",
                                       "No",
                                       nullptr,
                                       juce::ModalCallbackFunction::create([callback](int result) {
                                           if (callback)
                                           {
                                               callback(result != 0);
                                           }
                                       }));
}

void DetectView::setCycleQuality(int cycleIndex, bool isGood)
{
    if (cycleIndex >= 0 && cycleIndex != selectedCycleIndex_)
    {
        return;
    }

    const auto hasSelection = cycleIndex >= 0;
    markGoodToggle_.setToggleState(hasSelection && isGood, juce::dontSendNotification);
    markBadToggle_.setToggleState(hasSelection && !isGood, juce::dontSendNotification);
}

void DetectView::setCycleNotes(int cycleIndex, const std::string &notes)
{
    if (cycleIndex >= 0 && cycleIndex != selectedCycleIndex_)
    {
        return;
    }
    if (cycleNotesEditPending_ && cycleNotesEditCycleIndex_ == cycleIndex)
    {
        return;
    }

    cycleNotesEditor_.setText(cycleIndex >= 0 ? juce::String(notes) : juce::String(),
                              juce::dontSendNotification);
}

void DetectView::commitCycleNotes()
{
    if (!cycleNotesEditPending_)
    {
        return;
    }

    const auto row = cycleNotesEditCycleIndex_;
    const auto notes = cycleNotesEditor_.getText().toStdString();
    cycleNotesEditCycleIndex_ = -1;
    cycleNotesEditPending_ = false;
    if (row >= 0 && onCycleNotesChanged)
    {
        onCycleNotesChanged(row, notes);
    }
}

void DetectView::setSelectedCycleSpan(const int cycleIndex, const std::int64_t startSample, const std::int64_t endSample,
                                      const int sampleRate)
{
    if (cycleNotesEditPending_ && cycleNotesEditCycleIndex_ != cycleIndex)
    {
        commitCycleNotes();
    }
    selectedCycleStartSample_ = startSample;
    selectedCycleEndSample_ = endSample;
    selectedCycleSampleRate_ = static_cast<float>(std::max(0, sampleRate));
    const auto hasValidSpan = cycleIndex >= 0 && startSample >= 0 && endSample > startSample && sampleRate > 0;
    selectedCycleIndex_ = hasValidSpan ? cycleIndex : -1;
    if (!hasValidSpan)
    {
        setCycleQuality(-1, false);
        setCycleNotes(-1, {});
    }
    refreshSelectedCycleReadout();
    updateManualOperationAvailability();
}

void DetectView::refreshSelectedCycleReadout()
{
    const auto sampleRate = selectedCycleSampleRate_;
    if (selectedCycleIndex_ < 0 || selectedCycleStartSample_ < 0 ||
        selectedCycleEndSample_ <= selectedCycleStartSample_ || sampleRate <= 0.0f)
    {
        boundaryReadout_.setText("Select a detected cycle", juce::dontSendNotification);
        boundaryReadout_.setTooltip("Select a detected cycle to view its source boundaries.");
        return;
    }

    const auto startMilliseconds = static_cast<double>(selectedCycleStartSample_) * 1000.0 / sampleRate;
    const auto endMilliseconds = static_cast<double>(selectedCycleEndSample_) * 1000.0 / sampleRate;
    const juce::String text =
        "Start " + juce::String(std::to_string(selectedCycleStartSample_)) + " samples (" +
        juce::String(startMilliseconds, 3) + " ms)    End " +
        juce::String(std::to_string(selectedCycleEndSample_)) + " samples (" +
        juce::String(endMilliseconds, 3) + " ms)";
    boundaryReadout_.setText(text, juce::dontSendNotification);
    boundaryReadout_.setTooltip(text);
}

void DetectView::setManualOperationsEnabled(const bool enabled)
{
    manualOperationsEnabled_ = enabled;
    updateManualOperationAvailability();
}

void DetectView::updateManualOperationAvailability()
{
    const auto canEditSelectedCycle = manualOperationsEnabled_ && selectedCycleIndex_ >= 0;
    removeSelectedButton_.setEnabled(canEditSelectedCycle);
    snapToZeroCrossingButton_.setEnabled(canEditSelectedCycle);
    markGoodToggle_.setEnabled(canEditSelectedCycle);
    markBadToggle_.setEnabled(canEditSelectedCycle);
    cycleNotesEditor_.setEnabled(canEditSelectedCycle);
    undoButton_.setEnabled(manualOperationsEnabled_ && canUndo_);
    redoButton_.setEnabled(manualOperationsEnabled_ && canRedo_);
}

void DetectView::setUndoRedoEnabled(bool canUndo, bool canRedo)
{
    canUndo_ = canUndo;
    canRedo_ = canRedo;
    undoButton_.setEnabled(manualOperationsEnabled_ && canUndo_);
    redoButton_.setEnabled(manualOperationsEnabled_ && canRedo_);
}

}
