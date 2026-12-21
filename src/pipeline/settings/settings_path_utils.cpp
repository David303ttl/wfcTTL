// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings/settings_path_utils.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace david303ttl::wfcTTL::pipeline::settings {

namespace {

constexpr std::size_t kTrimmedPathPadding = 2U;
constexpr std::size_t kBackslashEscapeAdvance = 1U;
constexpr wchar_t kWhitespaceChars[] = L" \t\r\n";
constexpr wchar_t kForbiddenNameChars[] = L"<>:\"|?*/\\";

[[nodiscard]] std::wstring trim(std::wstring value)
{
    const auto first = value.find_first_not_of(kWhitespaceChars);
    if (first == std::wstring::npos)
    {
        return {};
    }

    const auto last = value.find_last_not_of(kWhitespaceChars);
    return value.substr(first, last - first + kBackslashEscapeAdvance);
}

}

std::filesystem::path normalizePersistedPath(const std::filesystem::path& path)
{
    auto wide = trim(path.wstring());
    if (wide.empty())
    {
        return {};
    }

    std::wstring collapsed;
    collapsed.reserve(wide.size());

    std::size_t index = 0;
    const bool hasUncPrefix = wide.size() >= kTrimmedPathPadding && wide[0] == L'\\' && wide[1] == L'\\';
    if (hasUncPrefix)
    {
        collapsed.append(L"\\\\");
        index = kTrimmedPathPadding;
        while (index < wide.size() && wide[index] == L'\\')
        {
            ++index;
        }
    }

    for (; index < wide.size(); ++index)
    {
        const auto ch = wide[index];
        collapsed.push_back(ch);
        if (ch != L'\\')
        {
            continue;
        }

        while (index + kBackslashEscapeAdvance < wide.size() && wide[index + kBackslashEscapeAdvance] == L'\\')
        {
            ++index;
        }
    }

    const auto normalized = std::filesystem::path(collapsed).lexically_normal();
    return normalized.empty() ? std::filesystem::path(std::move(collapsed)) : normalized;
}

std::filesystem::path sanitizeFolderPath(const std::filesystem::path& path)
{
    const auto normalized = normalizePersistedPath(path).lexically_normal();
    if (normalized.empty() || !normalized.is_absolute())
    {
        return {};
    }

    for (const auto& component : normalized.relative_path())
    {
        const auto name = component.wstring();
        if (name.empty())
        {
            continue;
        }
        if (name == L".." || name.back() == L' ' || name.back() == L'.')
        {
            return {};
        }
        for (const auto ch : name)
        {
            if (ch < 0x20 || std::wstring_view(kForbiddenNameChars).find(ch) != std::wstring_view::npos)
            {
                return {};
            }
        }
    }

    auto text = normalized.wstring();
    const auto rootLength = normalized.root_path().wstring().size();
    while (text.size() > rootLength && (text.back() == L'\\' || text.back() == L'/'))
    {
        text.pop_back();
    }
    return std::filesystem::path(text);
}

}
