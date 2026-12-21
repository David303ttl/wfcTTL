// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_CYCLE_SIMILARITY_H
#define DAVID303TTL_WFCTTL_DSP_CYCLE_SIMILARITY_H

#include <array>
#include <complex>
#include <cstddef>
#include <span>

namespace david303ttl::wfcTTL::dsp {

inline constexpr size_t kCycleShapeHarmonics = 64U;

struct CycleShape
{
    std::array<std::complex<float>, kCycleShapeHarmonics> harmonics{};
};

[[nodiscard]] CycleShape makeCycleShape(std::span<const float> cycle);

[[nodiscard]] float cycleSimilarity(const CycleShape &lhs, const CycleShape &rhs);

}

#endif
