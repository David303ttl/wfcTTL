// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/folder_reveal.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/helpers/path_helpers.h"

namespace david303ttl::wfcTTL::ui::helpers {

void revealFolderOrExplain(const std::filesystem::path &folder, const char *missingTitle, const char *missingPrefix)
{
    const auto directory = juceFileFromPath(folder);
    if (directory.exists())
    {
        directory.revealToUser();
        return;
    }
    juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon, missingTitle,
                                           juce::String(missingPrefix) + displayText(folder));
}

}
