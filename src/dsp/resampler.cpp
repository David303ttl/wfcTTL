// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/resampler.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace david303ttl::wfcTTL::dsp {

namespace {
constexpr double kZeroCrossings = 16.0;
constexpr double kCutoffFraction = 0.95;
constexpr int kTableResolution = 512;

[[nodiscard]] double blackman(const double x) noexcept
{
    const auto phase = std::numbers::pi * (x + 1.0);
    return 0.42 - 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
}

}

std::vector<float> resampleBandlimited(const std::span<const float> input, const int sourceRate, const int targetRate)
{
    if (input.empty() || sourceRate <= 0 || targetRate <= 0)
    {
        return {};
    }
    if (sourceRate == targetRate)
    {
        return {input.begin(), input.end()};
    }

    const auto inputSize = static_cast<long long>(input.size());
    const auto outputSize = std::max(
        1LL, std::llround(static_cast<long double>(inputSize) * targetRate / static_cast<long double>(sourceRate)));
    const auto step = static_cast<double>(sourceRate) / static_cast<double>(targetRate);
    const auto cutoff = kCutoffFraction * std::min(1.0, static_cast<double>(targetRate) / sourceRate);
    const auto halfWidth = kZeroCrossings / std::min(1.0, static_cast<double>(targetRate) / sourceRate);
    const auto reach = static_cast<long long>(std::ceil(halfWidth));

    const auto tableSize = static_cast<size_t>(std::ceil(halfWidth * kTableResolution)) + 2U;
    std::vector<float> table(tableSize);
    for (size_t index = 0; index < tableSize; ++index)
    {
        const auto distance = static_cast<double>(index) / kTableResolution;
        if (distance >= halfWidth)
        {
            table[index] = 0.0f;
            continue;
        }
        const auto arg = std::numbers::pi * cutoff * distance;
        const auto sinc = distance == 0.0 ? 1.0 : std::sin(arg) / arg;
        table[index] = static_cast<float>(cutoff * sinc * blackman(distance / halfWidth));
    }
    const auto kernel = [&table](const double distance) {
        const auto position = std::abs(distance) * kTableResolution;
        const auto lower = static_cast<size_t>(position);
        if (lower + 1U >= table.size())
        {
            return 0.0f;
        }
        const auto fraction = static_cast<float>(position - static_cast<double>(lower));
        return table[lower] + (table[lower + 1U] - table[lower]) * fraction;
    };

    std::vector<float> output(static_cast<size_t>(outputSize));
    for (long long outputIndex = 0; outputIndex < outputSize; ++outputIndex)
    {
        const auto centre = static_cast<double>(outputIndex) * step;
        const auto nearest = static_cast<long long>(std::floor(centre));
        const auto first = std::max(0LL, nearest - reach + 1);
        const auto last = std::min(inputSize - 1, nearest + reach);
        float sum = 0.0f;
        for (auto inputIndex = first; inputIndex <= last; ++inputIndex)
        {
            sum += input[static_cast<size_t>(inputIndex)] * kernel(centre - static_cast<double>(inputIndex));
        }
        output[static_cast<size_t>(outputIndex)] = sum;
    }
    return output;
}

}
