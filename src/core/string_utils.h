// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_STRING_UTILS_H
#define DAVID303TTL_WFCTTL_CORE_STRING_UTILS_H

#include <cctype>
#include <string>
#include <string_view>

namespace david303ttl::wfcTTL::core {

namespace detail {

constexpr std::string_view kDefaultSafeIdentifierFallback{"id"};

[[nodiscard]] inline char toLowerAsciiChar(const char value)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
}

[[nodiscard]] inline bool isAsciiSafeIdentifierChar(const char value)
{
    return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') || value == '_' || value == '-';
}

}

[[nodiscard]] inline std::string toLowerAscii(std::string_view value)
{
    std::string lowered;
    lowered.reserve(value.size());
    for (const auto character : value)
    {
        lowered.push_back(detail::toLowerAsciiChar(character));
    }
    return lowered;
}

[[nodiscard]] inline std::string toLowerAsciiSafeIdentifier(std::string_view value,
                                                            std::string_view fallback = detail::kDefaultSafeIdentifierFallback)
{
    std::string lowered;
    lowered.reserve(value.size());
    for (const auto character : value)
    {
        const auto lower = detail::toLowerAsciiChar(character);
        if (detail::isAsciiSafeIdentifierChar(lower))
        {
            lowered.push_back(lower);
        }
        else
        {
            lowered.push_back('_');
        }
    }

    while (!lowered.empty() && lowered.back() == '_')
    {
        lowered.pop_back();
    }

    if (lowered.empty())
    {
        return std::string(fallback);
    }
    return lowered;
}

}

#endif
