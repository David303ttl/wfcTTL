// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_RESAMPLER_H
#define DAVID303TTL_WFCTTL_DSP_RESAMPLER_H

#include <span>
#include <vector>

namespace david303ttl::wfcTTL::dsp {

[[nodiscard]] std::vector<float> resampleBandlimited(std::span<const float> input, int sourceRate, int targetRate);

}

#endif
