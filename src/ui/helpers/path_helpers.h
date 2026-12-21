// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_PATH_HELPERS_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_PATH_HELPERS_H

#include <filesystem>

#include <juce_core/juce_core.h>

namespace david303ttl::wfcTTL::ui::helpers {

[[nodiscard]] inline std::filesystem::path pathFromJuceFile(const juce::File &file)
{
    const auto fullPath = file.getFullPathName();
    return fullPath.isEmpty() ? std::filesystem::path{} : std::filesystem::path(fullPath.toWideCharPointer());
}

[[nodiscard]] inline juce::String displayText(const std::filesystem::path &path)
{
    return juce::String(path.wstring().c_str());
}

[[nodiscard]] inline juce::File juceFileFromPath(const std::filesystem::path &path)
{
    return path.empty() ? juce::File{} : juce::File(displayText(path));
}

}

#endif
