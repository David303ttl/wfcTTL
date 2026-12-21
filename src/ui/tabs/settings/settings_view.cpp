// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/settings/settings_view.h"

#include <algorithm>

#include "core/app_version.h"
#include "core/constants.h"
#include "ui/dark_theme.h"
#include "ui/helpers/path_helpers.h"
#include "ui/shortcut_bindings.h"

namespace david303ttl::wfcTTL::ui::settings {

namespace {
constexpr char kSystemOutputDisplayName[] = "System output";
constexpr int kContentMaxWidth = 760;
constexpr int kCaptionWidth = 170;
constexpr int kButtonWidth = 110;
constexpr int kLimitBoxWidth = 140;
constexpr int kShortcutLineHeight = 16;
constexpr float kHeadingFontHeight = 17.0f;
[[nodiscard]] juce::String formatShortcutList()
{
    juce::StringArray lines;
    for (const auto &binding : kShortcutBindings)
    {
        if (binding.listed)
            lines.add(juce::String(shortcutKeyLabel(binding)) + "    " +
                      juce::String(std::string(binding.description)));
    }
    return lines.joinIntoString("\n");
}

[[nodiscard]] constexpr int listedShortcutCount() noexcept
{
    int count = 0;
    for (const auto &binding : kShortcutBindings)
        count += binding.listed ? 1 : 0;
    return count;
}

constexpr int kShortcutLines = listedShortcutCount();


void styleHeading(juce::Label &label)
{
    label.setFont(juce::FontOptions(kHeadingFontHeight, juce::Font::bold));
    label.setColour(juce::Label::textColourId, theme::text);
}

void styleValue(juce::Label &label)
{
    label.setColour(juce::Label::backgroundColourId, theme::input);
    label.setColour(juce::Label::textColourId, theme::text);
}

[[nodiscard]] juce::String folderText(const std::filesystem::path &folder)
{
    return folder.empty() ? juce::String("Not chosen") : helpers::displayText(folder);
}
}

SettingsView::SettingsView()
{
    for (auto *heading : {&audioHeading_, &foldersHeading_, &limitsHeading_, &keysHeading_, &diagnosticsHeading_})
    {
        styleHeading(*heading);
        addAndMakeVisible(*heading);
    }
    for (auto *value : {&libraryFolderLabel_, &exportFolderLabel_, &logFolderLabel_})
    {
        styleValue(*value);
        addAndMakeVisible(*value);
    }
    for (auto *component : std::initializer_list<juce::Component *>{
             &outputDeviceLabel_, &outputDeviceBox_, &processingRateLabel_, &libraryFolderCaption_,
             &chooseLibraryFolderButton_, &openLibraryFolderButton_, &exportFolderCaption_, &chooseExportFolderButton_,
             &openExportFolderButton_, &audioLimitLabel_, &audioLimitBox_, &metadataLimitLabel_, &metadataLimitBox_,
             &shortcutsText_, &openLogFolderButton_, &versionLabel_})
    {
        addAndMakeVisible(*component);
    }

    outputDeviceBox_.setTooltip("Preview output device. Sources are analysed at its sample rate.");
    processingRateLabel_.setTooltip("Switching to a device with another rate reloads the open source.");
    chooseLibraryFolderButton_.setTooltip("Choose where Save Cycles stores cycles.");
    chooseExportFolderButton_.setTooltip("Choose where exports are written.");
    openLibraryFolderButton_.setTooltip("Show the library folder in Explorer.");
    openExportFolderButton_.setTooltip("Show the export folder in Explorer.");
    audioLimitBox_.setTooltip("Audio that decodes to more than this is rejected before it is read.");
    metadataLimitBox_.setTooltip("Settings, preset, library and export JSON files larger than this are rejected.");
    openLogFolderButton_.setTooltip("Show the diagnostic log folder in Explorer.");

    shortcutsText_.setText(formatShortcutList(), juce::dontSendNotification);
    shortcutsText_.setJustificationType(juce::Justification::topLeft);
    versionLabel_.setText(juce::String("Version ") + core::kAppVersion, juce::dontSendNotification);

    for (const auto mib : core::InputLimits::kAudioMiBChoices)
        audioLimitBox_.addItem(juce::String(mib) + " MiB", mib);
    for (const auto mib : core::InputLimits::kMetadataMiBChoices)
        metadataLimitBox_.addItem(juce::String(mib) + " MiB", mib);
    setInputLimits(core::InputLimits{});
    setProcessingSampleRate(core::constants::kDefaultSampleRate);

    outputDeviceBox_.onChange = [this]() {
        if (onOutputDeviceChanged)
            onOutputDeviceChanged(outputDeviceBox_.getSelectedId());
    };
    chooseLibraryFolderButton_.onClick = [this]() {
        if (onChooseLibraryFolder)
            onChooseLibraryFolder();
    };
    openLibraryFolderButton_.onClick = [this]() {
        if (onOpenLibraryFolder)
            onOpenLibraryFolder();
    };
    chooseExportFolderButton_.onClick = [this]() {
        if (onChooseExportFolder)
            onChooseExportFolder();
    };
    openExportFolderButton_.onClick = [this]() {
        if (onOpenExportFolder)
            onOpenExportFolder();
    };
    audioLimitBox_.onChange = [this]() { emitInputLimits(); };
    metadataLimitBox_.onChange = [this]() { emitInputLimits(); };
    openLogFolderButton_.onClick = [this]() {
        if (onOpenLogFolder)
            onOpenLogFolder();
    };
}

void SettingsView::setOutputDeviceList(const std::vector<app::PreviewDeviceOption> &devices,
                                       const int selectedId)
{
    outputDeviceBox_.setTextWhenNothingSelected("Saved output unavailable");
    outputDeviceBox_.clear(juce::dontSendNotification);
    outputDeviceBox_.addItem(kSystemOutputDisplayName, PreviewCoordinator::kSystemOutputItemId);
    int itemId = PreviewCoordinator::kFirstHardwareItemId;
    for (const auto &device : devices)
    {
        outputDeviceBox_.addItem(juce::String(device.deviceName), itemId++);
    }
    outputDeviceBox_.setSelectedId(selectedId, juce::dontSendNotification);
}

void SettingsView::setProcessingSampleRate(const int sampleRate)
{
    processingRateLabel_.setText("Sources are analysed at " + juce::String(sampleRate) + " Hz",
                                 juce::dontSendNotification);
}

void SettingsView::setFolders(const std::filesystem::path &libraryFolder, const std::filesystem::path &exportFolder)
{
    libraryFolderLabel_.setText(folderText(libraryFolder), juce::dontSendNotification);
    exportFolderLabel_.setText(folderText(exportFolder), juce::dontSendNotification);
    openLibraryFolderButton_.setEnabled(!libraryFolder.empty());
    openExportFolderButton_.setEnabled(!exportFolder.empty());
}

void SettingsView::setInputLimits(const core::InputLimits &limits)
{
    audioLimitBox_.setSelectedId(limits.audioMiB, juce::dontSendNotification);
    metadataLimitBox_.setSelectedId(limits.metadataMiB, juce::dontSendNotification);
}

void SettingsView::setLogFolder(const std::filesystem::path &folder)
{
    logFolderLabel_.setText(helpers::displayText(folder), juce::dontSendNotification);
}

void SettingsView::setFolderChoiceEnabled(const bool enabled)
{
    chooseLibraryFolderButton_.setEnabled(enabled);
    chooseExportFolderButton_.setEnabled(enabled);
}

void SettingsView::emitInputLimits()
{
    if (onInputLimitsChanged)
        onInputLimitsChanged(core::InputLimits{audioLimitBox_.getSelectedId(), metadataLimitBox_.getSelectedId()});
}

int SettingsView::contentHeight() const noexcept
{
    constexpr int kRows = 14;
    constexpr int kSections = 6;
    return kRows * (core::constants::kUiLayoutRowHeight + core::constants::kUiLayoutGap) +
           kSections * core::constants::kUiLayoutSectionGap + kShortcutLines * kShortcutLineHeight;
}

void SettingsView::resized()
{
    const auto rowHeight = core::constants::kUiLayoutRowHeight;
    const auto gap = core::constants::kUiLayoutGap;
    const auto sectionGap = core::constants::kUiLayoutSectionGap;
    auto bounds = getLocalBounds().reduced(sectionGap);
    bounds = bounds.withWidth(std::min(bounds.getWidth(), kContentMaxWidth));

    const auto heading = [&](juce::Label &label) {
        label.setBounds(bounds.removeFromTop(rowHeight));
        bounds.removeFromTop(gap);
    };
    const auto captionRow = [&](juce::Component &caption) {
        auto row = bounds.removeFromTop(rowHeight);
        bounds.removeFromTop(gap);
        caption.setBounds(row.removeFromLeft(kCaptionWidth));
        return row;
    };
    const auto folderRow = [&](juce::Label &caption, juce::Label &value, juce::Button &choose, juce::Button &open) {
        auto row = captionRow(caption);
        open.setBounds(row.removeFromRight(kButtonWidth));
        row.removeFromRight(gap);
        choose.setBounds(row.removeFromRight(kButtonWidth));
        row.removeFromRight(gap);
        value.setBounds(row);
    };

    heading(audioHeading_);
    outputDeviceBox_.setBounds(captionRow(outputDeviceLabel_));
    processingRateLabel_.setBounds(bounds.removeFromTop(rowHeight));
    bounds.removeFromTop(sectionGap);

    heading(foldersHeading_);
    folderRow(libraryFolderCaption_, libraryFolderLabel_, chooseLibraryFolderButton_, openLibraryFolderButton_);
    folderRow(exportFolderCaption_, exportFolderLabel_, chooseExportFolderButton_, openExportFolderButton_);
    bounds.removeFromTop(sectionGap);

    heading(limitsHeading_);
    audioLimitBox_.setBounds(captionRow(audioLimitLabel_).removeFromLeft(kLimitBoxWidth));
    metadataLimitBox_.setBounds(captionRow(metadataLimitLabel_).removeFromLeft(kLimitBoxWidth));
    bounds.removeFromTop(sectionGap);

    heading(keysHeading_);
    shortcutsText_.setBounds(bounds.removeFromTop(kShortcutLineHeight * kShortcutLines));
    bounds.removeFromTop(sectionGap);

    heading(diagnosticsHeading_);
    auto logRow = bounds.removeFromTop(rowHeight);
    bounds.removeFromTop(gap);
    openLogFolderButton_.setBounds(logRow.removeFromRight(kButtonWidth + kCaptionWidth / 2));
    logRow.removeFromRight(gap);
    logFolderLabel_.setBounds(logRow);
    versionLabel_.setBounds(bounds.removeFromTop(rowHeight));
}

SettingsPage::SettingsPage()
{
    setViewedComponent(&view_, false);
    setScrollBarsShown(true, false);
}

void SettingsPage::resized()
{
    juce::Viewport::resized();
    view_.setSize(getMaximumVisibleWidth(), std::max(view_.contentHeight(), getMaximumVisibleHeight()));
}

}
