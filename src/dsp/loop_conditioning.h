// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_LOOP_CONDITIONING_H
#define DAVID303TTL_WFCTTL_DSP_LOOP_CONDITIONING_H

#include <cstddef>
#include <span>
#include <vector>

#include "core/result.h"

namespace david303ttl::wfcTTL::dsp {

[[nodiscard]] std::vector<float> extractLoop(std::span<const float> source, int startSample, int endSample);

[[nodiscard]] core::Result<size_t>
phaseAlignInPlace(std::span<float> samples);

void normalizePeakInPlace(std::span<float> samples);

}

#endif
