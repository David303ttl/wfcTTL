// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/main_window.h"

#include "app/app_paths.h"
#include "core/diagnostic_log.h"
#include "core/storage_utils.h"
#include "ui/app_editor.h"
#include "ui/dark_theme.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr wchar_t kWindowStateFileName[] = L"window_state.txt";
}

MainWindow::MainWindow(const juce::String &title)
    : juce::DocumentWindow(title, theme::background, juce::DocumentWindow::allButtons),
      windowStatePath_(app::documentsDataRoot() / kWindowStateFileName)
{
    setUsingNativeTitleBar(true);
    setContentOwned(new AppEditor(), true);
    setResizable(true, false);

    const auto saved = core::storage::readUtf8Text(windowStatePath_, core::ErrorCode::FileNotFound);
    if (!saved || !restoreWindowStateFromString(juce::String::fromUTF8(saved.value().c_str())))
    {
        centreWithSize(getWidth(), getHeight());
    }

    setVisible(true);
}

MainWindow::~MainWindow()
{
    saveWindowState();
    clearContentComponent();
}

void MainWindow::closeButtonPressed() { juce::JUCEApplicationBase::quit(); }

void MainWindow::saveWindowState()
{
    const auto directory =
        core::storage::ensureDirectory(windowStatePath_.parent_path(), core::ErrorCode::StorageCommitFailed);
    const auto written = directory ? core::storage::writeUtf8Atomically(windowStatePath_,
                                                                   getWindowStateAsString().toStdString(),
                                                                   core::ErrorCode::StorageCommitFailed)
                                   : directory;
    if (!written)
    {
        core::diagnostics::write(core::diagnostics::Level::Warning, "window",
                                 std::string("window state not saved: ") + written.error().message);
    }
}

}
