// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_NUMERIC_UTILS_H
#define DAVID303TTL_WFCTTL_CORE_NUMERIC_UTILS_H

#include <bit>
#include <charconv>
#include <limits>
#include <concepts>
#include <optional>
#include <span>
#include <string_view>
#include <vector>
#include <cmath>
#include <algorithm>

namespace david303ttl::wfcTTL::core {

[[nodiscard]] inline bool allFinite(std::span<const float> values) noexcept
{
    return !values.empty() &&
           std::all_of(values.begin(), values.end(),
                       [](float value) { return std::isfinite(value); });
}

[[nodiscard]] inline bool allFinite(const std::vector<float>& values) noexcept
{
    return allFinite(std::span<const float>(values));
}

template <std::signed_integral Int>
[[nodiscard]] inline std::optional<Int> parseInteger(std::string_view text, Int minValue)
{
    if (text.empty())
    {
        return std::nullopt;
    }

    Int value{};
    const auto *const begin = text.data();
    const auto *const end = begin + text.size();
    const auto [parsedUntil, error] = std::from_chars(begin, end, value);
    if (error != std::errc{} || parsedUntil != end || value < minValue)
    {
        return std::nullopt;
    }

    return value;
}

[[nodiscard]] constexpr int nextPowerOfTwo(const size_t value) noexcept
{
    constexpr auto maxSize = std::bit_floor(static_cast<size_t>(std::numeric_limits<int>::max()));
    return value <= maxSize ? static_cast<int>(std::bit_ceil(value)) : 0;
}

}

#endif
