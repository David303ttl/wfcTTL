// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_INPUT_LIMITS_H
#define DAVID303TTL_WFCTTL_CORE_INPUT_LIMITS_H

#include <algorithm>
#include <array>
#include <cstdint>

namespace david303ttl::wfcTTL::core {

struct InputLimits
{
    static constexpr std::array<int, 5> kAudioMiBChoices{256, 512, 1024, 2048, 4096};
    static constexpr std::array<int, 4> kMetadataMiBChoices{1, 4, 16, 64};
    static constexpr int kDefaultAudioMiB = 2048;
    static constexpr int kDefaultMetadataMiB = 16;

    int audioMiB{kDefaultAudioMiB};
    int metadataMiB{kDefaultMetadataMiB};

    [[nodiscard]] static constexpr bool isAudioChoice(const int mib) noexcept
    {
        return std::find(kAudioMiBChoices.begin(), kAudioMiBChoices.end(), mib) != kAudioMiBChoices.end();
    }
    [[nodiscard]] static constexpr bool isMetadataChoice(const int mib) noexcept
    {
        return std::find(kMetadataMiBChoices.begin(), kMetadataMiBChoices.end(), mib) != kMetadataMiBChoices.end();
    }
    [[nodiscard]] static constexpr std::uint64_t toBytes(const int mib) noexcept
    {
        return static_cast<std::uint64_t>(mib) << 20U;
    }

    bool operator==(const InputLimits &) const = default;
};

[[nodiscard]] InputLimits inputLimits() noexcept;
void setInputLimits(InputLimits limits) noexcept;

}

#endif
