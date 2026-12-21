// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_SHORTCUT_BINDINGS_H
#define DAVID303TTL_WFCTTL_UI_SHORTCUT_BINDINGS_H

#include <array>
#include <string>
#include <string_view>

#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::ui {

struct ShortcutBinding
{
    ShortcutAction action;
    int keyCode;
    bool ctrl;
    bool shift;
    bool activeInTextInput;
    bool listed;
    std::string_view description;
};

inline constexpr int kShortcutEscapeKey = 27;
inline constexpr int kShortcutEnterKey = '\r';

inline constexpr std::array kShortcutBindings{
    ShortcutBinding{ShortcutAction::ImportFiles, 'O', true, false, false, true, "Open audio files"},
    ShortcutBinding{ShortcutAction::ShowImportTab, '1', true, false, false, true, "Import tab"},
    ShortcutBinding{ShortcutAction::ShowDetectTab, '2', true, false, false, true, "Detect tab"},
    ShortcutBinding{ShortcutAction::ShowLibraryTab, '3', true, false, false, true, "Library tab"},
    ShortcutBinding{ShortcutAction::ShowExportTab, '4', true, false, false, true, "Export tab"},
    ShortcutBinding{ShortcutAction::Analyze, kShortcutEnterKey, true, false, false, true, "Analyze"},
    ShortcutBinding{ShortcutAction::TogglePreview, ' ', false, false, false, true, "Preview on / off"},
    ShortcutBinding{ShortcutAction::IncludeCycle, 'I', true, false, false, true, "Include the selected cycle"},
    ShortcutBinding{ShortcutAction::ExcludeCycle, 'I', true, true, false, true, "Exclude the selected cycle"},
    ShortcutBinding{ShortcutAction::Repick, 'R', true, false, false, true, "Re-Pick"},
    ShortcutBinding{ShortcutAction::GenerateChainSet, 'G', true, true, false, true, "Generate Chain Set"},
    ShortcutBinding{ShortcutAction::SelectAllCycles, 'A', true, false, false, true,
                    "Select all visible Library cycles"},
    ShortcutBinding{ShortcutAction::ZoomIn, '=', true, false, false, true, "Zoom the waveform in"},
    ShortcutBinding{ShortcutAction::ZoomIn, '+', true, true, false, false, "Zoom the waveform in"},
    ShortcutBinding{ShortcutAction::ZoomOut, '-', true, false, false, true, "Zoom the waveform out"},
    ShortcutBinding{ShortcutAction::Export, 'E', true, false, false, true, "Export"},
    ShortcutBinding{ShortcutAction::Undo, 'Z', true, false, false, true, "Undo"},
    ShortcutBinding{ShortcutAction::Redo, 'Y', true, false, false, true, "Redo"},
    ShortcutBinding{ShortcutAction::OpenDeviceSettings, ',', true, false, false, true, "Choose the output device"},
    ShortcutBinding{ShortcutAction::Cancel, kShortcutEscapeKey, false, false, true, true,
                    "Cancel the running operation"},
};

[[nodiscard]] inline std::string shortcutKeyLabel(const ShortcutBinding &binding)
{
    std::string label;
    if (binding.ctrl)
        label += "Ctrl+";
    if (binding.shift)
        label += "Shift+";
    switch (binding.keyCode)
    {
    case kShortcutEscapeKey:
        return label + "Esc";
    case kShortcutEnterKey:
        return label + "Enter";
    case ' ':
        return label + "Space";
    default:
        return label + static_cast<char>(binding.keyCode);
    }
}

}

#endif
