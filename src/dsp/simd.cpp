// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/simd.h"

#include "core/constants.h"

#if defined(_M_X64) || defined(_M_IX86)
#include <immintrin.h>
#include <intrin.h>
#endif

namespace david303ttl::wfcTTL::dsp
{

namespace
{
namespace constants = ::david303ttl::wfcTTL::core::constants;

float sumScalar(std::span<const float> input) noexcept
{
    float total = 0.0f;
    for (const auto value : input)
    {
        total += value;
    }
    return total;
}

float sumSquaresScalar(std::span<const float> input) noexcept
{
    float total = 0.0f;
    for (const auto value : input)
    {
        total += value * value;
    }
    return total;
}

void subtractScalar(std::span<const float> input, const float amount,
                    std::span<float> output) noexcept
{
    for (size_t index = 0; index < input.size(); ++index)
    {
        output[index] = input[index] - amount;
    }
}

#if defined(_M_X64) || defined(_M_IX86)
bool cpuSupportsAvx2() noexcept
{
    int cpuInfo[4]{};
    __cpuid(cpuInfo, constants::kCpuLeafFeatures);

    const bool osxsave =
        (cpuInfo[constants::kCpuidEcxRegisterIndex] & (1 << constants::kBitOsxsave)) != 0;
    const bool avx = (cpuInfo[constants::kCpuidEcxRegisterIndex] & (1 << constants::kBitAvx)) != 0;
    if (!(osxsave && avx))
    {
        return false;
    }

    const auto xcr0 = _xgetbv(constants::kXcrIndexXcr0);
    const bool ymmEnabled = (xcr0 & constants::kYmmStateMask) == constants::kYmmStateMask;
    if (!ymmEnabled)
    {
        return false;
    }

    __cpuidex(cpuInfo, constants::kCpuLeafExtendedFeatures, constants::kCpuSubleafZero);
    return (cpuInfo[constants::kCpuidEbxRegisterIndex] & (1 << constants::kBitAvx2)) != 0;
}

float horizontalAdd(__m256 values) noexcept
{
    alignas(constants::kAvxAlignmentBytes) float lanes[constants::kAvxLaneCount];
    _mm256_store_ps(lanes, values);
    float total = 0.0f;
    for (const auto lane : lanes)
    {
        total += lane;
    }
    return total;
}

float sumAvx2(std::span<const float> input) noexcept
{
    __m256 total = _mm256_setzero_ps();
    size_t index = 0;
    for (; index + constants::kAvxLaneCount <= input.size(); index += constants::kAvxLaneCount)
    {
        total = _mm256_add_ps(total, _mm256_loadu_ps(input.data() + index));
    }

    auto result = horizontalAdd(total);
    for (const auto value : input.subspan(index))
    {
        result += value;
    }
    return result;
}

float sumSquaresAvx2(std::span<const float> input) noexcept
{
    __m256 total = _mm256_setzero_ps();
    size_t index = 0;
    for (; index + constants::kAvxLaneCount <= input.size(); index += constants::kAvxLaneCount)
    {
        const auto values = _mm256_loadu_ps(input.data() + index);
        total = _mm256_add_ps(total, _mm256_mul_ps(values, values));
    }

    auto result = horizontalAdd(total);
    for (const auto value : input.subspan(index))
    {
        result += value * value;
    }
    return result;
}

void subtractAvx2(std::span<const float> input, const float amount,
                  std::span<float> output) noexcept
{
    const auto offset = _mm256_set1_ps(amount);
    size_t index = 0;
    for (; index + constants::kAvxLaneCount <= input.size(); index += constants::kAvxLaneCount)
    {
        const auto values = _mm256_loadu_ps(input.data() + index);
        _mm256_storeu_ps(output.data() + index, _mm256_sub_ps(values, offset));
    }
    for (; index < input.size(); ++index)
    {
        output[index] = input[index] - amount;
    }
}
#endif

}

CpuCapabilities detectCpuCapabilities() noexcept
{
    CpuCapabilities capabilities{};

#if defined(_M_X64) || defined(_M_IX86)
    int cpuInfo[4]{};
    __cpuid(cpuInfo, constants::kCpuLeafFeatures);
    capabilities.sse41 =
        (cpuInfo[constants::kCpuidEcxRegisterIndex] & (1 << constants::kBitSse41)) != 0;
    capabilities.fma =
        (cpuInfo[constants::kCpuidEcxRegisterIndex] & (1 << constants::kBitFma)) != 0;
    capabilities.avx2 = cpuSupportsAvx2();
#endif

    return capabilities;
}

Dispatch makeDispatch(const bool enableSimd) noexcept
{
    Dispatch dispatch{};
    dispatch.simdRequested = enableSimd;
    if (!enableSimd)
    {
        return dispatch;
    }

    const auto capabilities = detectCpuCapabilities();
    if (capabilities.avx2)
    {
        dispatch.simdEnabled = true;
        dispatch.backend = SimdBackend::Avx2;
    }
    return dispatch;
}

float sum(const std::span<const float> input, const Dispatch dispatch) noexcept
{
#if defined(_M_X64) || defined(_M_IX86)
    if (dispatch.backend == SimdBackend::Avx2 && dispatch.simdEnabled)
    {
        return sumAvx2(input);
    }
#endif
    return sumScalar(input);
}

float sumSquares(const std::span<const float> input, const Dispatch dispatch) noexcept
{
#if defined(_M_X64) || defined(_M_IX86)
    if (dispatch.backend == SimdBackend::Avx2 && dispatch.simdEnabled)
    {
        return sumSquaresAvx2(input);
    }
#endif
    return sumSquaresScalar(input);
}

void subtract(const std::span<const float> input, const float amount, const std::span<float> output,
              const Dispatch dispatch) noexcept
{
#if defined(_M_X64) || defined(_M_IX86)
    if (dispatch.backend == SimdBackend::Avx2 && dispatch.simdEnabled)
    {
        subtractAvx2(input, amount, output);
        return;
    }
#endif
    subtractScalar(input, amount, output);
}

}
