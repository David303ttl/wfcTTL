// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include <algorithm>
#include <initializer_list>
#include <vector>

#include "core/constants.h"
#include "ui/layout/layout_manager.h"
#include "ui/main-panel_ui_ids.h"
#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

namespace panel_ids = david303ttl::wfcTTL::ui::panel_ids;

namespace {
constexpr int kAnalyzeButtonRowDivisor = 3;
constexpr int kSettingsColumnDivisor = 4;
constexpr int kSettingsColumnMinWidth = 260;
constexpr int kSettingsColumnMaxWidth = 340;
constexpr int kInspectorColumnDivisor = 5;
constexpr int kInspectorColumnMinWidth = 220;
constexpr int kInspectorColumnMaxWidth = 280;
constexpr int kPrimaryButtonHeight = 40;
constexpr int kSliderCaptionWidth = 110;
constexpr int kAdvancedSectionHorizontalInset = 4;
constexpr int kAdvancedSectionHorizontalPadding = 8;
constexpr int kAdvancedSectionGap = 4;
}

void DetectView::layoutAdvancedSettingsContent()
{
    if (!advancedSettingsContent_ || !advancedSettingsViewport_)
        return;

    using namespace core::constants;

    const int contentWidth = advancedSettingsViewport_->getWidth();
    if (contentWidth <= 0)
        return;

    int y = kUiLayoutAdvancedViewportTopInset;
    const int rowHeight = kUiLayoutAdvancedContentRowHeight;
    const int sectionHeaderHeight = kUiLayoutSectionHeaderHeight;
    const int sectionGap = kAdvancedSectionGap;

    const int innerWidth = contentWidth - (kAdvancedSectionHorizontalInset + kAdvancedSectionHorizontalPadding);
    const int captionWidth = std::min(kSliderCaptionWidth, innerWidth / 2);
    const auto rowBounds = [&]() {
        const juce::Rectangle<int> row{kAdvancedSectionHorizontalInset, y, innerWidth, rowHeight};
        y += rowHeight + sectionGap;
        return row;
    };

    struct Row
    {
        juce::Component *caption;
        std::vector<juce::Component *> controls;
    };

    const auto layoutSection = [&](int sectionIndex, std::initializer_list<Row> rows) {
        auto &header = sectionButtons_[static_cast<size_t>(sectionIndex)];
        header.setBounds(kAdvancedSectionHorizontalInset, y, innerWidth, sectionHeaderHeight);
        y += sectionHeaderHeight + sectionGap;

        const bool expanded = header.getToggleState();
        auto &description = sectionDescriptions_[static_cast<size_t>(sectionIndex)];
        description.setVisible(expanded);
        description.setBounds({});
        if (expanded)
        {
            description.setBounds(kAdvancedSectionHorizontalInset, y, innerWidth, kSectionDescriptionHeight);
            y += kSectionDescriptionHeight + sectionGap;
        }

        for (const auto &row : rows)
        {
            if (row.caption != nullptr)
                row.caption->setVisible(expanded);
            for (auto *control : row.controls)
                control->setVisible(expanded);
            if (!expanded)
            {
                if (row.caption != nullptr)
                    row.caption->setBounds({});
                for (auto *control : row.controls)
                    control->setBounds({});
                continue;
            }

            auto bounds = rowBounds();
            if (row.caption != nullptr)
                row.caption->setBounds(bounds.removeFromLeft(captionWidth));
            layout::LayoutManager::layoutEqualRow(bounds, row.controls, sectionGap);
        }
    };

    layoutSection(detail::kSectionRobustness,
                  {{&zcHysteresisCaption_, {&detectZcHysteresisSlider_}},
                   {&zcModeCaption_, {&detectZcModeBox_}},
                   {&consensusThresholdCaption_, {&detectConsensusThresholdSlider_}},
                   {nullptr, {&detectAdaptiveToleranceToggle_}}});

    layoutSection(detail::kSectionLimits,
                  {{&minCycleRmsCaption_, {&detectMinCycleRmsSlider_}},
                   {&maxBoundaryOffsetCaption_, {&detectMaxBoundaryOffsetSlider_}},
                   {&maxCyclesModeCCaption_, {&detectMaxCyclesModeCSlider_}},
                   {nullptr, {&detectEnableSpectralToggle_}}});

    layoutSection(detail::kSectionSelectionStrategy,
                  {{&balanceByCaption_, {&selectionBalanceByBox_}},
                   {&numBinsCaption_, {&selectionNumBinsBox_}},
                   {&advancedSimilarityLimitCaption_, {&selectionSimilarityLimitSlider_}},
                   {&seedCaption_, {&selectionSeedEditor_}}});

    layoutSection(detail::kSectionSelectionQuality,
                  {{&minConfidenceCaption_, {&selectionMinConfidenceEditor_}},
                   {&centroidRangeCaption_, {&selectionCentroidRangeEditor_}},
                   {&f0RangeCaption_, {&selectionF0RangeEditor_}}});

    layoutSection(detail::kSectionFallbackRules,
                  {{nullptr, {&selectionUnboundedToggle_}},
                   {&chainLimitCaption_, {&selectionChainLimitBox_}}});

    layoutSection(detail::kSectionPresetOps,
                  {{nullptr, {&runtimePresetBox_}},
                   {nullptr, {&presetStateLabel_}},
                   {nullptr, {&applyRuntimePresetButton_, &saveRuntimePresetButton_}},
                   {nullptr, {&duplicateRuntimePresetButton_, &renameRuntimePresetButton_}},
                   {nullptr, {&resetRuntimePresetButton_, &deleteRuntimePresetButton_}}});

    const int totalHeight = y + kUiLayoutAdvancedViewportBottomInset;
    advancedSettingsContent_->setSize(contentWidth, totalHeight);
}

void DetectView::resized()
{
    using namespace core::constants;

    auto bounds = getLocalBounds();
    const auto take = [](juce::Rectangle<int> &area, const int height = kUiLayoutRowHeight) {
        auto line = area.removeFromTop(height);
        area.removeFromTop(kUiLayoutGap);
        return line;
    };
    const auto takeBottom = [](juce::Rectangle<int> &area, const int height = kUiLayoutRowHeight) {
        auto line = area.removeFromBottom(height);
        area.removeFromBottom(kUiLayoutGap);
        return line;
    };
    const auto detectAdvanced = detectTierAdvancedButton_.getToggleState();

    auto settings = bounds.removeFromLeft(
        std::clamp(bounds.getWidth() / kSettingsColumnDivisor, kSettingsColumnMinWidth, kSettingsColumnMaxWidth));
    bounds.removeFromLeft(kSectionGap);
    auto tierRow = take(settings);
    detectTierBasicButton_.setBounds(tierRow.removeFromLeft(kTierButtonWidth));
    tierRow.removeFromLeft(kSectionGap);
    detectTierAdvancedButton_.setBounds(tierRow.removeFromLeft(kTierButtonWidth));
    detectModeBox_.setBounds(take(settings));
    auto targetRow = take(settings);
    detectTargetFrameChangeButton_.setBounds(targetRow.removeFromRight(std::min(kCompactButtonWidth, targetRow.getWidth())));
    targetRow.removeFromRight(kSectionGap);
    detectTargetFrameInfo_.setBounds(targetRow);
    const auto captioned = [&](juce::Label &caption, juce::Slider &slider) {
        auto line = take(settings);
        caption.setBounds(line.removeFromLeft(std::min(kSliderCaptionWidth, line.getWidth() / 2)));
        slider.setBounds(line);
    };
    captioned(minCycleLengthCaption_, detectMinCycleLengthSlider_);
    captioned(maxCycleLengthCaption_, detectMaxCycleLengthSlider_);
    captioned(cycleToleranceCaption_, detectCycleToleranceSlider_);
    selectionStrategyBox_.setBounds(take(settings));
    layout::LayoutManager::layoutEqualRow(takeBottom(settings), {&resetDetectionButton_, &resetSelectionButton_},
                                          kSectionGap);
    if (!detectAdvanced)
    {
        const auto thresholdUnique =
            selectionStrategyBox_.getSelectedId() == panel_ids::kSelectionStrategyThresholdUniqueItemId;
        if (thresholdUnique)
        {
            captioned(similarityLimitCaption_, selectionSimilarityLimitBasicSlider_);
        }
        else
        {
            similarityLimitCaption_.setBounds({});
            selectionSimilarityLimitBasicSlider_.setBounds({});
        }
        detectSharedSettingsHint_.setBounds(take(settings, kUiLayoutStatusHeight));
        detectAdvancedTierHint_.setBounds({});
        operationStatusLabel_.setBounds({});
        advancedSettingsViewport_->setBounds({});
    }
    else
    {
        similarityLimitCaption_.setBounds({});
        selectionSimilarityLimitBasicSlider_.setBounds({});
        detectSharedSettingsHint_.setBounds({});
        detectAdvancedTierHint_.setBounds(take(settings, kUiLayoutStatusHeight));
        operationStatusLabel_.setBounds(takeBottom(settings));
        advancedSettingsViewport_->setBounds(settings);
        layoutAdvancedSettingsContent();
    }

    auto inspector = bounds.removeFromRight(
        std::clamp(bounds.getWidth() / kInspectorColumnDivisor, kInspectorColumnMinWidth, kInspectorColumnMaxWidth));
    bounds.removeFromRight(kSectionGap);
    boundaryReadout_.setBounds(take(inspector, kUiLayoutStatusHeight));
    layout::LayoutManager::layoutEqualRow(take(inspector), {&markGoodToggle_, &markBadToggle_}, kSectionGap);
    cycleNotesEditor_.setBounds(take(inspector));
    layout::LayoutManager::layoutEqualRow(take(inspector), {&removeSelectedButton_, &snapToZeroCrossingButton_},
                                          kSectionGap);
    layout::LayoutManager::layoutEqualRow(take(inspector), {&undoButton_, &redoButton_}, kSectionGap);
    previewMuteToggle_.setBounds(takeBottom(inspector));
    previewGainSlider_.setBounds(takeBottom(inspector));
    previewButton_.setBounds(takeBottom(inspector, kPrimaryButtonHeight));

    detectStatus_.setBounds(take(bounds, detectStatusMultiline_ ? kUiLayoutStatusHeight : kUiLayoutRowHeight));
    auto actionRow = take(bounds, kPrimaryButtonHeight);
    analyzeButton_.setBounds(actionRow.removeFromLeft(
        std::min(std::max(kCompactButtonWidth, actionRow.getWidth() / kAnalyzeButtonRowDivisor), actionRow.getWidth())));
    actionRow.removeFromLeft(kSectionGap);
    layout::LayoutManager::layoutEqualRow(actionRow, {&autoPickButton_, &repickButton_, &generateChainSetButton_},
                                          kSectionGap);
    auto boundaryRow = take(bounds);
    boundaryEditToggle_.setBounds(boundaryRow.removeFromLeft(std::min(kBoundaryEditToggleWidth, boundaryRow.getWidth())));
    boundaryRow.removeFromLeft(kSectionGap);
    boundarySnapZeroCrossingToggle_.setBounds(
        boundaryRow.removeFromLeft(std::min(kBoundarySnapToggleWidth, boundaryRow.getWidth())));
    boundaryRow.removeFromLeft(kSectionGap);
    layout::LayoutManager::layoutEqualRow(boundaryRow, {&reextractButton_, &resetBoundariesButton_}, kSectionGap);
    layout::LayoutManager::splitVerticalRemainder(bounds, cycleGrid_, detectFrameView_, kUiLayoutListMinHeight,
                                                  kUiLayoutFrameViewMinHeight);
}

}
