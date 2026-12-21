// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_PRIMITIVES_H
#define DAVID303TTL_WFCTTL_DSP_PRIMITIVES_H

#include <span>
#include <functional>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "dsp/simd.h"
#include "dsp/work_buffer.h"

namespace david303ttl::wfcTTL::dsp {

enum class ZeroCrossingDirection
{
    Positive,
    Negative,
    Both
};

struct ZeroCrossingOptions
{
    ZeroCrossingDirection direction{ZeroCrossingDirection::Both};
    bool useHysteresis{true};
    float hysteresisRatio{core::constants::kDefaultZcHysteresisRatio};
};

[[nodiscard]] core::Result<std::vector<float>> removeDcOffset(std::span<const float> input,
                                                              WorkBuffer &workBuffer,
                                                              Dispatch dispatch);
[[nodiscard]] core::Result<float> computeRms(std::span<const float> input, Dispatch dispatch);
[[nodiscard]] core::Result<float> computeRms(const core::AudioBuffer &buffer, WorkBuffer &workBuffer,
                                             Dispatch dispatch);
[[nodiscard]] core::Result<std::vector<int>>
findZeroCrossings(std::span<const float> input, ZeroCrossingOptions options = {},
                  const std::function<bool()> &cancelRequested = {});

}

#endif
