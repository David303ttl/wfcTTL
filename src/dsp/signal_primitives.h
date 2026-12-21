// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_SIGNAL_PRIMITIVES_H
#define DAVID303TTL_WFCTTL_DSP_SIGNAL_PRIMITIVES_H

#include <cstddef>
#include <span>

namespace david303ttl::wfcTTL::dsp::signal_primitives {

[[nodiscard]] double computeMean(std::span<const float> samples) noexcept;

[[nodiscard]] std::size_t findStrongestPositiveZeroCrossing(std::span<const float> samples) noexcept;

[[nodiscard]] bool hasWrapAroundPositiveZeroCrossing(std::span<const float> samples) noexcept;

void subtractScalarInPlace(std::span<float> samples, double value) noexcept;

}

#endif
