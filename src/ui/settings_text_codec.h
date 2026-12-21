// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_SETTINGS_TEXT_CODEC_H
#define DAVID303TTL_WFCTTL_UI_SETTINGS_TEXT_CODEC_H

#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "core/numeric_utils.h"

namespace david303ttl::wfcTTL::ui::text_codec {

inline constexpr int kFloatListPrecision = 3;
inline constexpr int kRangeListPrecision = 1;

[[nodiscard]] inline std::optional<float> parseFiniteFloat(const std::string_view text) noexcept
{
    if (text.empty())
    {
        return std::nullopt;
    }

    float value{};
    const auto *const begin = text.data();
    const auto *const end = begin + text.size();
    const auto [parsedUntil, error] = std::from_chars(begin, end, value, std::chars_format::general);
    if (error != std::errc{} || parsedUntil != end || !std::isfinite(value))
    {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] inline std::string trim(std::string value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
    {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1U);
}

[[nodiscard]] inline std::optional<int> parseOptionalInt(const std::string &text, bool &ok)
{
    ok = true;
    const auto normalized = trim(text);
    if (normalized.empty())
    {
        return std::nullopt;
    }
    const auto parsed = core::parseInteger<int>(normalized, std::numeric_limits<int>::min());
    ok = parsed.has_value();
    return parsed;
}

[[nodiscard]] inline std::optional<float> parseOptionalFloat(const std::string &text, bool &ok)
{
    ok = true;
    const auto normalized = trim(text);
    if (normalized.empty())
    {
        return std::nullopt;
    }
    const auto parsed = parseFiniteFloat(normalized);
    ok = parsed.has_value();
    return parsed;
}

[[nodiscard]] inline std::optional<std::pair<float, float>> parseOptionalRange(const std::string &text, bool &ok)
{
    ok = true;
    const auto normalized = trim(text);
    if (normalized.empty())
    {
        return std::nullopt;
    }

    const auto comma = normalized.find(',');
    if (comma == std::string::npos || normalized.find(',', comma + 1U) != std::string::npos)
    {
        ok = false;
        return std::nullopt;
    }
    const auto low = parseFiniteFloat(trim(normalized.substr(0, comma)));
    const auto high = parseFiniteFloat(trim(normalized.substr(comma + 1U)));
    if (!low.has_value() || !high.has_value())
    {
        ok = false;
        return std::nullopt;
    }
    return std::pair<float, float>{*low, *high};
}

[[nodiscard]] inline std::string formatOptionalFloat(const std::optional<float> value)
{
    if (!value.has_value())
    {
        return {};
    }
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream << std::setprecision(kFloatListPrecision) << *value;
    return stream.str();
}

[[nodiscard]] inline std::string formatOptionalRange(const std::optional<std::pair<float, float>> &range)
{
    if (!range.has_value())
    {
        return {};
    }
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream << std::setprecision(kRangeListPrecision) << range->first << ", " << range->second;
    return stream.str();
}

}

#endif
