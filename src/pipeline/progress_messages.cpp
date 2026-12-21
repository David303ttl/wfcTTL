// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/progress_messages.h"

#include <cstddef>
#include <array>

namespace david303ttl::wfcTTL::pipeline::progress_messages {

namespace {

constexpr std::size_t kMessageCount = static_cast<std::size_t>(MessageKey::StageFailed) + 1U;

constexpr std::array<std::string_view, kMessageCount> kMessages{
    std::string_view{"Decode started"},
    std::string_view{"Decode completed"},
    std::string_view{"Analyze started"},
    std::string_view{"Analyze completed"},
    std::string_view{"Selection started"},
    std::string_view{"Selection completed"},
    std::string_view{"Export staging started"},
    std::string_view{"Export commit started"},
    std::string_view{"Export committed"},
    std::string_view{"Saving cycles to the library"},
    std::string_view{"Cycles saved to the library"},
    std::string_view{"Stage failed"},
};

}

std::string_view text(const MessageKey key) noexcept
{
    const auto index = static_cast<std::size_t>(key);
    if (index >= kMessageCount)
    {
        return {};
    }

    return kMessages[index];
}

}
