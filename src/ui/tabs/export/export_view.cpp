// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export_view.h"

#include <algorithm>

#include "ui/layout/layout_manager.h"
#include "ui/helpers/ui_setup_helpers.h"
#include "ui/main-panel_ui_ids.h"
#include "ui/ui_constants.h"

namespace david303ttl::wfcTTL::ui::tabs {

namespace {
constexpr int kTierButtonWidth = 80;
constexpr int kSectionGap = core::constants::kUiLayoutSectionGap;
constexpr int kCompactButtonWidth = core::constants::kUiLayoutCompactButtonWidth;
constexpr int kCompactNotesRows = 4;
constexpr int kChainSelectorWidth = 150;
constexpr int kExportTierRadioGroupId = 2;
constexpr int kPercent = 100;
constexpr int kSettingsColumnPercent = 34;
constexpr int kSettingsColumnMinWidth = 300;
constexpr int kSettingsColumnMaxWidth = 440;
constexpr int kPrimaryButtonHeight = 40;
constexpr int kCaptionWidth = 130;
constexpr size_t kBasicSettingCount = 3;
constexpr char kSharedSettingsHint[] =
    "Cycles per chain is shared across tabs; Frame Length sets export sample length.";
constexpr char kAdvancedTierHint[] = "Advanced export controls.";

constexpr float kDiagnosticsBackgroundAlpha = 0.35f;
}

namespace ui_helpers = david303ttl::wfcTTL::ui::helpers;

using ui_helpers::ComboBoxSetup;
using ui_helpers::ComboItem;
using ui_helpers::UiSetupHelpers;

ExportView::ExportView()
    : resetExportButton_("Reset Export"),
      exportButton_("Export"),
      previewButton_("Preview"),
      cancelButton_("Cancel"),
      dismissCrashNoticeButton_("Dismiss Crash"),
      openExportDirButton_("Open in Explorer"),
      targetLengthCyclesToggle_("Target-length cycles"),
      tierBasicButton_("Basic"),
      tierAdvancedButton_("Advanced")
{
    sharedSettingsHintLabel_.setText(kSharedSettingsHint,
                                     juce::dontSendNotification);
    advancedTierHintLabel_.setText(kAdvancedTierHint, juce::dontSendNotification);
    exportPathInfoLabel_.setText("Export root: pending", juce::dontSendNotification);

    UiSetupHelpers::configureIntegerComboBox(
        targetFrameBox_, core::constants::kDigitaktFrameCountOptions,
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Target cycle count for chain building.",
                      .scrollWheelEnabled = std::nullopt});

    for (const auto &rate : core::constants::kExportRates)
    {
        sampleRateBox_.addItem(juce::String(rate.label.data(), rate.label.size()), rate.sampleRate);
    }
    sampleRateBox_.setName("Sample Rate");
    sampleRateBox_.setTooltip("Sample rate of the exported WAV files.");
    setFrameLengthOptions(core::constants::kDefaultSampleRate);
    frameLengthBox_.setName("Frame Length");
    frameLengthBox_.setTooltip("Samples per frame in each exported chain.");

    UiSetupHelpers::configureComboBox(
        resamplerPolicyBox_,
        {ComboItem{"HQ bandlimited", panel_ids::kExportResamplerHighQualityItemId},
         ComboItem{"Linear fallback", panel_ids::kExportResamplerLinearFallbackItemId}},
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Resampler policy.",
                      .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureComboBox(
        ditherModeBox_,
        {ComboItem{"TPDF", panel_ids::kExportDitherTpdfItemId},
         ComboItem{"None", panel_ids::kExportDitherNoneItemId}},
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Dither mode.",
                      .scrollWheelEnabled = std::nullopt});

    UiSetupHelpers::configureIntegerComboBox(
        numBinsBox_, core::constants::kSelectionNumBinsOptions,
        ComboBoxSetup{.selectedId = std::nullopt,
                      .name = nullptr,
                      .tooltip = "Shared bin count.",
                      .scrollWheelEnabled = false});

    resetExportButton_.setTooltip("Restore export settings to defaults.");
    sharedSettingsHintLabel_.setTooltip(
        "Changes affect Auto-Pick/Re-Pick/Generate Chain Set and Export.");
    exportButton_.setTooltip("Export selected chain.");
    previewButton_.setTooltip("Audition the focused cycle with the export preparation settings.");
    cancelButton_.setTooltip("Cancel current operation.");
    dismissCrashNoticeButton_.setTooltip("Dismiss crash notice.");
    openExportDirButton_.setTooltip("Open directory of the last successful export.");
    targetLengthCyclesToggle_.setTooltip(
        "Also write each exported cycle as its own WAV at the frame length, under cycles/len<N>/.");
    cycleFilenameTemplateEditor_.setTextToShowWhenEmpty("Cycle filename template", juce::Colours::grey);
    cycleFilenameTemplateLabel_.setText("Cycle filename", juce::dontSendNotification);
    constexpr std::array<const char *, 6> kCaptions{"Cycles per chain", "Sample rate", "Frame length",
                                                   "Resampler",        "Dither",      "Balance bins"};
    for (size_t index = 0; index < settingCaptions_.size(); ++index)
    {
        settingCaptions_[index].setText(kCaptions[index], juce::dontSendNotification);
        addAndMakeVisible(settingCaptions_[index]);
    }
    cycleFilenameTemplateEditor_.setTooltip("Cycle filename stem; use {export}, {group}, {id}. The .wav extension is added automatically.");

    diagnosticsView_.setMultiLine(true);
    diagnosticsView_.setReadOnly(true);
    diagnosticsView_.setColour(juce::TextEditor::backgroundColourId,
                               juce::Colours::black.withAlpha(kDiagnosticsBackgroundAlpha));
    diagnosticsView_.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    frameViewCaption_.setTooltip("The selected exported chain: every cycle prepared at the export frame length "
                                 "and sample rate, before dither and 16-bit quantization.");
    chainSelector_.setTooltip("Choose which exported chain to display.");
    detailsToggle_.setClickingTogglesState(true);
    detailsToggle_.setTooltip("Show technical details: detection telemetry and preview device statistics.");

    tierBasicButton_.setClickingTogglesState(true);
    tierAdvancedButton_.setClickingTogglesState(true);
    tierBasicButton_.setRadioGroupId(kExportTierRadioGroupId, juce::dontSendNotification);
    tierAdvancedButton_.setRadioGroupId(kExportTierRadioGroupId, juce::dontSendNotification);
    tierBasicButton_.setToggleState(true, juce::dontSendNotification);
    tierBasicButton_.setTooltip("Show basic export settings.");
    tierAdvancedButton_.setTooltip("Show advanced export settings.");

    for (auto *component : {
             static_cast<juce::Component *>(&statusLabel_),
             static_cast<juce::Component *>(&sharedSettingsHintLabel_),
             static_cast<juce::Component *>(&advancedTierHintLabel_),
             static_cast<juce::Component *>(&targetFrameBox_),
             static_cast<juce::Component *>(&sampleRateBox_),
             static_cast<juce::Component *>(&frameLengthBox_),
             static_cast<juce::Component *>(&resamplerPolicyBox_),
             static_cast<juce::Component *>(&ditherModeBox_),
             static_cast<juce::Component *>(&numBinsBox_),
             static_cast<juce::Component *>(&resetExportButton_),
             static_cast<juce::Component *>(&exportButton_),
             static_cast<juce::Component *>(&previewButton_),
             static_cast<juce::Component *>(&previewPolicyLabel_),
             static_cast<juce::Component *>(&cancelButton_),
             static_cast<juce::Component *>(&dismissCrashNoticeButton_),
             static_cast<juce::Component *>(&openExportDirButton_),
             static_cast<juce::Component *>(&targetLengthCyclesToggle_),
             static_cast<juce::Component *>(&cycleFilenameTemplateLabel_),
             static_cast<juce::Component *>(&cycleFilenameTemplateEditor_),
             static_cast<juce::Component *>(&exportPathInfoLabel_),
             static_cast<juce::Component *>(&diagnosticsView_),
             static_cast<juce::Component *>(&detailsToggle_),
             static_cast<juce::Component *>(&frameView_),
             static_cast<juce::Component *>(&frameViewCaption_),
             static_cast<juce::Component *>(&chainSelector_),
             static_cast<juce::Component *>(&tierBasicButton_),
             static_cast<juce::Component *>(&tierAdvancedButton_),
         })
    {
        addAndMakeVisible(*component);
    }
}

std::array<juce::ComboBox *, 6> ExportView::settingBoxes() noexcept
{
    return {&targetFrameBox_, &sampleRateBox_, &frameLengthBox_,
            &resamplerPolicyBox_, &ditherModeBox_, &numBinsBox_};
}

void ExportView::resized()
{
    auto bounds = getLocalBounds();
    const auto exportAdvanced = !tierBasicButton_.getToggleState();

    auto settings = bounds.removeFromLeft(
        std::clamp(bounds.getWidth() * kSettingsColumnPercent / kPercent, kSettingsColumnMinWidth, kSettingsColumnMaxWidth));
    bounds.removeFromLeft(kSectionGap);
    auto tierRow = layout::LayoutManager::takeRow(settings);
    tierBasicButton_.setBounds(tierRow.removeFromLeft(kTierButtonWidth));
    tierRow.removeFromLeft(kSectionGap);
    tierAdvancedButton_.setBounds(tierRow.removeFromLeft(kTierButtonWidth));

    sharedSettingsHintLabel_.setBounds(exportAdvanced ? juce::Rectangle<int>{} : layout::LayoutManager::takeRow(settings));
    advancedTierHintLabel_.setBounds(exportAdvanced ? layout::LayoutManager::takeRow(settings) : juce::Rectangle<int>{});
    const auto boxes = settingBoxes();
    for (size_t index = 0; index < boxes.size(); ++index)
    {
        if (index >= kBasicSettingCount && !exportAdvanced)
        {
            settingCaptions_[index].setBounds({});
            continue;
        }
        auto line = layout::LayoutManager::takeRow(settings);
        settingCaptions_[index].setBounds(line.removeFromLeft(std::min(kCaptionWidth, line.getWidth() / 2)));
        boxes[index]->setBounds(line);
    }
    settings.removeFromTop(kSectionGap);
    targetLengthCyclesToggle_.setBounds(layout::LayoutManager::takeRow(settings));
    cycleFilenameTemplateLabel_.setBounds(layout::LayoutManager::takeRow(settings));
    cycleFilenameTemplateEditor_.setBounds(layout::LayoutManager::takeRow(settings));
    settings.removeFromTop(kSectionGap);
    auto resetRow = layout::LayoutManager::takeRow(settings);
    resetExportButton_.setBounds(resetRow.removeFromLeft(std::min(kCompactButtonWidth, resetRow.getWidth())));

    const auto row = core::constants::kUiLayoutRowHeight;
    const auto gap = core::constants::kUiLayoutGap;
    layout::LayoutManager::layoutEqualRow(layout::LayoutManager::takeRow(bounds, kPrimaryButtonHeight),
                                          {&exportButton_, &previewButton_, &cancelButton_, &openExportDirButton_,
                                           &dismissCrashNoticeButton_},
                                          kSectionGap);
    statusLabel_.setBounds(layout::LayoutManager::takeRow(bounds, core::constants::kUiLayoutStatusHeight));
    previewPolicyLabel_.setBounds(layout::LayoutManager::takeRow(bounds, core::constants::kUiLayoutStatusHeight));
    exportPathInfoLabel_.setBounds(layout::LayoutManager::takeRow(bounds));

    const auto notesHeight = detailsToggle_.getToggleState() ? bounds.getHeight() / 3 : kCompactNotesRows * row;
    diagnosticsView_.setBounds(bounds.removeFromBottom(std::min(notesHeight, bounds.getHeight() / 2)));
    auto notesRow = bounds.removeFromBottom(row);
    detailsToggle_.setBounds(notesRow.removeFromRight(std::min(kCompactButtonWidth, notesRow.getWidth())));
    bounds.removeFromBottom(gap);
    auto captionRow = bounds.removeFromTop(row);
    chainSelector_.setBounds(captionRow.removeFromLeft(std::min(kChainSelectorWidth, captionRow.getWidth() / 2)));
    captionRow.removeFromLeft(kSectionGap);
    frameViewCaption_.setBounds(captionRow);
    bounds.removeFromTop(gap);
    frameView_.setBounds(bounds);
}

void ExportView::setChainPlan(const int chainCount, const int cyclesPerChain, const int chainCycleCount)
{
    juce::String basic = kSharedSettingsHint;
    juce::String advanced = kAdvancedTierHint;
    const auto total = chainCount * cyclesPerChain;
    if (chainCycleCount >= cyclesPerChain)
    {
        const juce::String plan = juce::String(chainCount) + (chainCount == 1 ? " chain of " : " chains of ") +
                                  juce::String(cyclesPerChain) + " cycles";
        if (chainCycleCount > total)
        {
            basic = plan + " = " + juce::String(total) + " used (" + juce::String(chainCycleCount - total) + " of " +
                    juce::String(chainCycleCount) + " export chain cycles ignored).";
        }
        else if (chainCycleCount < total)
        {
            basic = plan + ": " + juce::String(total - chainCycleCount) +
                    " more cycles taken from available cycles.";
        }
        else
        {
            basic = plan + ".";
        }
        advanced = basic;
    }
    sharedSettingsHintLabel_.setText(basic, juce::dontSendNotification);
    advancedTierHintLabel_.setText(advanced, juce::dontSendNotification);
}

void ExportView::setFrameLengthOptions(const int sampleRate)
{
    frameLengthBox_.clear(juce::dontSendNotification);
    for (const auto length : core::constants::exportFrameLengths(sampleRate))
    {
        auto text = juce::String(length);
        if (const auto note = core::constants::tunedNote(length); !note.empty())
        {
            text << " (" << juce::String(note.data(), note.size()) << ")";
        }
        frameLengthBox_.addItem(text, length);
    }
}

juce::Label &ExportView::statusLabel() noexcept { return statusLabel_; }
juce::Label &ExportView::sharedSettingsHintLabel() noexcept { return sharedSettingsHintLabel_; }
juce::Label &ExportView::advancedTierHintLabel() noexcept { return advancedTierHintLabel_; }
juce::ComboBox &ExportView::targetFrameBox() noexcept { return targetFrameBox_; }
juce::ComboBox &ExportView::frameLengthBox() noexcept { return frameLengthBox_; }
juce::ComboBox &ExportView::sampleRateBox() noexcept { return sampleRateBox_; }
juce::ComboBox &ExportView::resamplerPolicyBox() noexcept { return resamplerPolicyBox_; }
juce::ComboBox &ExportView::ditherModeBox() noexcept { return ditherModeBox_; }
juce::ComboBox &ExportView::numBinsBox() noexcept { return numBinsBox_; }
juce::TextButton &ExportView::resetExportButton() noexcept { return resetExportButton_; }
juce::TextButton &ExportView::exportButton() noexcept { return exportButton_; }
juce::TextButton &ExportView::previewButton() noexcept { return previewButton_; }
juce::Label &ExportView::previewPolicyLabel() noexcept { return previewPolicyLabel_; }
juce::TextButton &ExportView::cancelButton() noexcept { return cancelButton_; }
juce::TextButton &ExportView::dismissCrashNoticeButton() noexcept { return dismissCrashNoticeButton_; }
juce::TextButton &ExportView::openExportDirButton() noexcept { return openExportDirButton_; }
juce::ToggleButton &ExportView::targetLengthCyclesToggle() noexcept { return targetLengthCyclesToggle_; }
juce::TextEditor &ExportView::cycleFilenameTemplateEditor() noexcept { return cycleFilenameTemplateEditor_; }
juce::Label &ExportView::exportPathInfoLabel() noexcept { return exportPathInfoLabel_; }
juce::Label &ExportView::frameViewCaption() noexcept { return frameViewCaption_; }
juce::ComboBox &ExportView::chainSelector() noexcept { return chainSelector_; }
juce::TextButton &ExportView::detailsToggle() noexcept { return detailsToggle_; }
juce::TextEditor &ExportView::diagnosticsView() noexcept { return diagnosticsView_; }
FrameViewComponent &ExportView::frameView() noexcept { return frameView_; }
juce::TextButton &ExportView::tierBasicButton() noexcept { return tierBasicButton_; }
juce::TextButton &ExportView::tierAdvancedButton() noexcept { return tierAdvancedButton_; }

}
