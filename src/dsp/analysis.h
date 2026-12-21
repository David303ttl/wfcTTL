// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_ANALYSIS_H
#define DAVID303TTL_WFCTTL_DSP_ANALYSIS_H

#include <span>
#include <vector>

#include "core/result.h"

namespace david303ttl::wfcTTL::dsp {

struct YinEstimate
{
    float f0Hz{0.0f};
    float confidence{0.0f};
    float periodSamples{0.0f};
    bool valid{false};
};

[[nodiscard]] core::Result<std::vector<float>> resampleLoopBandlimited(std::span<const float> input,
                                                                        int targetLength, int kernelRadius);
[[nodiscard]] std::vector<float> resampleLoopLinear(std::span<const float> input, int targetLength);
[[nodiscard]] YinEstimate estimateFundamentalYin(std::span<const float> signal, int sampleRate,
                                                 int minPeriod, int maxPeriod, float threshold,
                                                 float confidenceFloor);
[[nodiscard]] float computeOddEvenHarmonicRatio(std::span<const float> signal, float f0Hz,
                                                int sampleRate);

}

#endif
