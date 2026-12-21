// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/settings/settings_controller.h"

#include "core/diagnostic_log.h"
#include "core/input_limits.h"
#include "ui/helpers/folder_reveal.h"
#include "ui/main-panel.h"
#include "ui/tabs/settings/settings_view.h"

namespace david303ttl::wfcTTL::ui::settings {

namespace {
constexpr char kMissingFolderDialogTitle[] = "Folder Not Found";
constexpr char kMissingFolderDialogPrefix[] = "The folder does not exist:\n";
constexpr char kMissingLogFolderDialogTitle[] = "Log Folder Not Found";
constexpr char kMissingLogFolderDialogPrefix[] = "The log folder does not exist:\n";
}

SettingsController::SettingsController(SettingsView &view, MainPanel &panel) : view_(view), panel_(panel) {}

void SettingsController::initialize()
{
    view_.onOutputDeviceChanged = [this](const int itemId) { handleOutputDeviceChanged(itemId); };
    view_.onChooseLibraryFolder = [this]() {
        panel_.chooseFolder("Choose the library folder", panel_.libraryFolder(),
                            [this](const std::filesystem::path &folder) {
                                static_cast<void>(panel_.setLibraryFolder(folder));
                            });
    };
    view_.onChooseExportFolder = [this]() {
        panel_.chooseFolder("Choose the export folder", panel_.exportFolder(),
                            [this](const std::filesystem::path &folder) {
                                static_cast<void>(panel_.setExportFolder(folder));
                            });
    };
    view_.onOpenLibraryFolder = [this]() {
        helpers::revealFolderOrExplain(panel_.libraryFolder(), kMissingFolderDialogTitle, kMissingFolderDialogPrefix);
    };
    view_.onOpenExportFolder = [this]() {
        helpers::revealFolderOrExplain(panel_.exportFolder(), kMissingFolderDialogTitle, kMissingFolderDialogPrefix);
    };
    view_.onInputLimitsChanged = [this](const core::InputLimits limits) {
        core::setInputLimits(limits);
        panel_.persistUserSettings(true);
    };
    view_.onOpenLogFolder = [this]() {
        helpers::revealFolderOrExplain(core::diagnostics::logFilePath(panel_.appDataRoot()).parent_path(),
                                       kMissingLogFolderDialogTitle, kMissingLogFolderDialogPrefix);
    };
    refreshView();
}

void SettingsController::refreshView()
{
    view_.setFolders(panel_.libraryFolder(), panel_.exportFolder());
    view_.setInputLimits(core::inputLimits());
    view_.setProcessingSampleRate(panel_.processingSampleRate());
    view_.setLogFolder(core::diagnostics::logFilePath(panel_.appDataRoot()).parent_path());
}

void SettingsController::handleOutputDeviceChanged(const int itemId)
{
    panel_.applySelectedPreviewOutput(itemId);
    panel_.refreshView();
}

}
