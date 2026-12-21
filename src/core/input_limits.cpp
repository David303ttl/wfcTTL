// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/input_limits.h"

#include <atomic>

namespace david303ttl::wfcTTL::core {

namespace {
std::atomic<int> gAudioMiB{InputLimits::kDefaultAudioMiB};
std::atomic<int> gMetadataMiB{InputLimits::kDefaultMetadataMiB};
}

InputLimits inputLimits() noexcept
{
    return InputLimits{gAudioMiB.load(std::memory_order_relaxed), gMetadataMiB.load(std::memory_order_relaxed)};
}

void setInputLimits(const InputLimits limits) noexcept
{
    gAudioMiB.store(InputLimits::isAudioChoice(limits.audioMiB) ? limits.audioMiB : InputLimits::kDefaultAudioMiB,
                    std::memory_order_relaxed);
    gMetadataMiB.store(InputLimits::isMetadataChoice(limits.metadataMiB) ? limits.metadataMiB
                                                                          : InputLimits::kDefaultMetadataMiB,
                       std::memory_order_relaxed);
}

}
