// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_SIMD_H
#define DAVID303TTL_WFCTTL_DSP_SIMD_H

#include <span>

namespace david303ttl::wfcTTL::dsp {

enum class SimdBackend
{
    Scalar,
    Avx2
};

struct CpuCapabilities
{
    bool sse41{false};
    bool avx2{false};
    bool fma{false};
};

struct Dispatch
{
    bool simdRequested{true};
    bool simdEnabled{false};
    SimdBackend backend{SimdBackend::Scalar};
};

[[nodiscard]] CpuCapabilities detectCpuCapabilities() noexcept;
[[nodiscard]] Dispatch makeDispatch(bool enableSimd) noexcept;

[[nodiscard]] float sum(std::span<const float> input, Dispatch dispatch) noexcept;
[[nodiscard]] float sumSquares(std::span<const float> input, Dispatch dispatch) noexcept;
void subtract(std::span<const float> input, float amount, std::span<float> output,
              Dispatch dispatch) noexcept;

}

#endif
