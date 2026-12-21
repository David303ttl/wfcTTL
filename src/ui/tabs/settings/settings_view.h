// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_SETTINGS_SETTINGS_VIEW_H
#define DAVID303TTL_WFCTTL_UI_TABS_SETTINGS_SETTINGS_VIEW_H

#include <filesystem>
#include <functional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/input_limits.h"
#include "ui/preview_coordinator.h"

namespace david303ttl::wfcTTL::ui::settings {

class SettingsView : public juce::Component
{
  public:
    SettingsView();

    std::function<void(int)> onOutputDeviceChanged;
    std::function<void()> onChooseLibraryFolder;
    std::function<void()> onOpenLibraryFolder;
    std::function<void()> onChooseExportFolder;
    std::function<void()> onOpenExportFolder;
    std::function<void(core::InputLimits)> onInputLimitsChanged;
    std::function<void()> onOpenLogFolder;

    void setOutputDeviceList(const std::vector<app::PreviewDeviceOption> &devices, int selectedId);
    void setProcessingSampleRate(int sampleRate);
    void setFolders(const std::filesystem::path &libraryFolder, const std::filesystem::path &exportFolder);
    void setInputLimits(const core::InputLimits &limits);
    void setLogFolder(const std::filesystem::path &folder);
    void setFolderChoiceEnabled(bool enabled);

    [[nodiscard]] juce::ComboBox &outputDeviceBox() noexcept { return outputDeviceBox_; }
    [[nodiscard]] juce::TextButton &openLogFolderButton() noexcept { return openLogFolderButton_; }
    [[nodiscard]] const juce::Label &processingRateLabel() const noexcept { return processingRateLabel_; }
    [[nodiscard]] const juce::Label &libraryFolderLabel() const noexcept { return libraryFolderLabel_; }
    [[nodiscard]] const juce::Label &shortcutsText() const noexcept { return shortcutsText_; }
    [[nodiscard]] const juce::Label &versionLabel() const noexcept { return versionLabel_; }

    [[nodiscard]] int contentHeight() const noexcept;

    void resized() override;

  private:
    juce::Label audioHeading_{{}, "Audio output"};
    juce::Label outputDeviceLabel_{{}, "Output device"};
    juce::ComboBox outputDeviceBox_;
    juce::Label processingRateLabel_;

    juce::Label foldersHeading_{{}, "Folders"};
    juce::Label libraryFolderCaption_{{}, "Library"};
    juce::Label libraryFolderLabel_;
    juce::TextButton chooseLibraryFolderButton_{"Choose..."};
    juce::TextButton openLibraryFolderButton_{"Open"};
    juce::Label exportFolderCaption_{{}, "Exports"};
    juce::Label exportFolderLabel_;
    juce::TextButton chooseExportFolderButton_{"Choose..."};
    juce::TextButton openExportFolderButton_{"Open"};

    juce::Label limitsHeading_{{}, "Input limits"};
    juce::Label audioLimitLabel_{{}, "Max decoded audio"};
    juce::ComboBox audioLimitBox_;
    juce::Label metadataLimitLabel_{{}, "Max metadata file"};
    juce::ComboBox metadataLimitBox_;

    juce::Label keysHeading_{{}, "Keyboard"};
    juce::Label shortcutsText_;

    juce::Label diagnosticsHeading_{{}, "Diagnostics"};
    juce::Label logFolderLabel_;
    juce::TextButton openLogFolderButton_{"Open Log Folder"};
    juce::Label versionLabel_;

    void emitInputLimits();
};

class SettingsPage : public juce::Viewport
{
  public:
    SettingsPage();

    [[nodiscard]] SettingsView &view() noexcept { return view_; }

    void resized() override;

  private:
    SettingsView view_;
};

}

#endif
