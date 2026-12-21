// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include <initializer_list>

#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

void DetectView::wireInternalSignals()
{
    analyzeButton_.onClick = [this]() {
        if (onAnalyzeClicked)
            onAnalyzeClicked();
    };

    reextractButton_.onClick = [this]() {
        if (onReextractClicked)
            onReextractClicked();
    };

    resetBoundariesButton_.onClick = [this]() {
        if (onResetBoundariesClicked)
            onResetBoundariesClicked();
    };

    autoPickButton_.onClick = [this]() {
        if (onAutoPickClicked)
            onAutoPickClicked();
    };

    repickButton_.onClick = [this]() {
        if (onRepickClicked)
            onRepickClicked();
    };

    generateChainSetButton_.onClick = [this]() {
        if (onGenerateChainSetClicked)
            onGenerateChainSetClicked();
    };

    previewButton_.onClick = [this]() {
        if (onPreviewClicked)
            onPreviewClicked();
    };

    boundaryEditToggle_.onClick = [this]() {
        if (onBoundaryEditToggled)
            onBoundaryEditToggled(boundaryEditToggle_.getToggleState());
    };

    boundarySnapZeroCrossingToggle_.onClick = [this]() {
        if (onBoundarySnapToggled)
            onBoundarySnapToggled(boundarySnapZeroCrossingToggle_.getToggleState());
    };

    detectModeBox_.onChange = [this]() {
        if (onDetectModeChanged)
            onDetectModeChanged(detectModeBox_.getSelectedId());
    };

    detectMinCycleLengthSlider_.onValueChange = [this]() {
        if (onMinCycleLengthChanged)
            onMinCycleLengthChanged(detectMinCycleLengthSlider_.getValue());
    };

    detectMaxCycleLengthSlider_.onValueChange = [this]() {
        if (onMaxCycleLengthChanged)
            onMaxCycleLengthChanged(detectMaxCycleLengthSlider_.getValue());
    };

    detectCycleToleranceSlider_.onValueChange = [this]() {
        if (onCycleToleranceChanged)
            onCycleToleranceChanged(detectCycleToleranceSlider_.getValue());
    };

    detectZcHysteresisSlider_.onValueChange = [this]() {
        if (onZcHysteresisChanged)
            onZcHysteresisChanged(detectZcHysteresisSlider_.getValue());
    };

    detectZcModeBox_.onChange = [this]() {
        if (onZcModeChanged)
            onZcModeChanged(detectZcModeBox_.getSelectedId());
    };

    detectAdaptiveToleranceToggle_.onClick = [this]() {
        if (onAdaptiveToleranceToggled)
            onAdaptiveToleranceToggled(detectAdaptiveToleranceToggle_.getToggleState());
    };

    detectConsensusThresholdSlider_.onValueChange = [this]() {
        if (onConsensusThresholdChanged)
            onConsensusThresholdChanged(detectConsensusThresholdSlider_.getValue());
    };

    detectMinCycleRmsSlider_.onValueChange = [this]() {
        if (onMinCycleRmsChanged)
            onMinCycleRmsChanged(detectMinCycleRmsSlider_.getValue());
    };

    detectMaxBoundaryOffsetSlider_.onValueChange = [this]() {
        if (onMaxBoundaryOffsetChanged)
            onMaxBoundaryOffsetChanged(detectMaxBoundaryOffsetSlider_.getValue());
    };

    detectMaxCyclesModeCSlider_.onValueChange = [this]() {
        if (onMaxCyclesModeCChanged)
            onMaxCyclesModeCChanged(detectMaxCyclesModeCSlider_.getValue());
    };

    detectEnableSpectralToggle_.onClick = [this]() {
        if (onEnableSpectralToggled)
            onEnableSpectralToggled(detectEnableSpectralToggle_.getToggleState());
    };

    selectionStrategyBox_.onChange = [this]() {
        if (onSelectionStrategyChanged)
            onSelectionStrategyChanged(selectionStrategyBox_.getSelectedId());
    };

    selectionBalanceByBox_.onChange = [this]() {
        if (onBalanceByChanged)
            onBalanceByChanged(selectionBalanceByBox_.getSelectedId());
    };

    selectionNumBinsBox_.onChange = [this]() {
        if (onNumBinsChanged)
            onNumBinsChanged(selectionNumBinsBox_.getSelectedId());
    };

    auto commitSimilarityLimit = [this](double value) {
        if (onSimilarityLimitChanged)
            onSimilarityLimitChanged(value);
    };

    selectionSimilarityLimitSlider_.onValueChange = [this, commitSimilarityLimit]() {
        commitSimilarityLimit(selectionSimilarityLimitSlider_.getValue());
    };

    selectionSimilarityLimitBasicSlider_.onValueChange = [this, commitSimilarityLimit]() {
        commitSimilarityLimit(selectionSimilarityLimitBasicSlider_.getValue());
    };

    auto commitTextEditor = [this](const std::string &value, auto &callback) {
        if (callback)
            callback(value);
    };

    selectionSeedEditor_.onFocusLost = [this, commitTextEditor]() {
        commitTextEditor(selectionSeedEditor_.getText().toStdString(), onSeedChanged);
    };

    selectionMinConfidenceEditor_.onFocusLost = [this, commitTextEditor]() {
        commitTextEditor(selectionMinConfidenceEditor_.getText().toStdString(), onMinConfidenceChanged);
    };

    selectionCentroidRangeEditor_.onFocusLost = [this, commitTextEditor]() {
        commitTextEditor(selectionCentroidRangeEditor_.getText().toStdString(), onCentroidRangeChanged);
    };

    selectionF0RangeEditor_.onFocusLost = [this, commitTextEditor]() {
        commitTextEditor(selectionF0RangeEditor_.getText().toStdString(), onF0RangeChanged);
    };

    selectionUnboundedToggle_.onClick = [this]() {
        if (onUnboundedToggled)
            onUnboundedToggled(selectionUnboundedToggle_.getToggleState());
    };

    selectionChainLimitBox_.onChange = [this]() {
        if (onChainLimitChanged)
            onChainLimitChanged(selectionChainLimitBox_.getSelectedId());
    };

    runtimePresetBox_.onChange = [this]() {
        if (onRuntimePresetSelected)
            onRuntimePresetSelected(runtimePresetBox_.getSelectedId());
    };

    applyRuntimePresetButton_.onClick = [this]() {
        if (onApplyPresetClicked)
            onApplyPresetClicked();
    };
    saveRuntimePresetButton_.onClick = [this]() {
        if (onSavePresetClicked)
            onSavePresetClicked();
    };
    duplicateRuntimePresetButton_.onClick = [this]() {
        if (onDuplicatePresetClicked)
            onDuplicatePresetClicked();
    };
    renameRuntimePresetButton_.onClick = [this]() {
        if (onRenamePresetClicked)
            onRenamePresetClicked();
    };
    resetRuntimePresetButton_.onClick = [this]() {
        if (onResetPresetClicked)
            onResetPresetClicked();
    };
    deleteRuntimePresetButton_.onClick = [this]() {
        if (onDeletePresetClicked)
            onDeletePresetClicked();
    };

    resetDetectionButton_.onClick = [this]() {
        if (onResetDetectionClicked)
            onResetDetectionClicked();
    };

    resetSelectionButton_.onClick = [this]() {
        if (onResetSelectionClicked)
            onResetSelectionClicked();
    };

    previewGainSlider_.onValueChange = [this]() {
        if (onPreviewGainChanged)
            onPreviewGainChanged(previewGainSlider_.getValue());
    };
    auto wireDragSignals = [this](juce::Slider &slider) {
        slider.onDragStart = [this]() {
            if (onSettingsDragStarted)
            {
                onSettingsDragStarted();
            }
        };
        slider.onDragEnd = [this]() {
            if (onSettingsDragEnded)
            {
                onSettingsDragEnded();
            }
        };
    };
    for (auto *slider : std::initializer_list<juce::Slider *>{
             &detectMinCycleLengthSlider_,
             &detectMaxCycleLengthSlider_,
             &detectCycleToleranceSlider_,
             &detectZcHysteresisSlider_,
             &detectConsensusThresholdSlider_,
             &detectMinCycleRmsSlider_,
             &detectMaxBoundaryOffsetSlider_,
             &detectMaxCyclesModeCSlider_,
             &selectionSimilarityLimitBasicSlider_,
             &selectionSimilarityLimitSlider_,
             &previewGainSlider_})
    {
        wireDragSignals(*slider);
    }

    previewMuteToggle_.onClick = [this]() {
        if (onPreviewMuteToggled)
            onPreviewMuteToggled(previewMuteToggle_.getToggleState());
    };

    detectTierBasicButton_.onClick = [this]() {
        if (onTierBasicClicked)
            onTierBasicClicked(true);
    };

    detectTierAdvancedButton_.onClick = [this]() {
        if (onTierAdvancedClicked)
            onTierAdvancedClicked(true);
    };

    for (int index = 0; index < kDetectSectionCount; ++index)
    {
        sectionButtons_[static_cast<size_t>(index)].onClick = [this, index]() {
            if (onSectionExpansionChanged)
                onSectionExpansionChanged(index, sectionButtons_[static_cast<size_t>(index)].getToggleState());
            layoutAdvancedSettingsContent();
        };
    }

    detectTargetFrameChangeButton_.onClick = [this]() {
        if (onTargetFrameChangeClicked)
            onTargetFrameChangeClicked();
    };

    cycleGrid_.onCycleSelected = [this](const int index) {
        commitCycleNotes();
        setSelectedCycleSpan(-1, 0, 0, 0);
        setCycleQuality(-1, false);
        setCycleNotes(-1, {});
        if (onCycleSelected)
        {
            onCycleSelected(index);
        }
    };

    detectFrameView_.setBoundaryChangeCallback([this](const std::vector<int> &boundaries) {
        if (onBoundariesChanged)
            onBoundariesChanged(boundaries);
    });
    detectFrameView_.setBoundaryDragEndedCallback([this]() {
        if (onBoundaryDragEnded)
        {
            onBoundaryDragEnded();
        }
    });
}

}
