// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/signal_primitives.h"

#include <limits>

namespace david303ttl::wfcTTL::dsp::signal_primitives {

namespace {

constexpr std::size_t kMinimumSamplesForCrossing = 2U;
constexpr std::size_t kNoCrossingIndex = 0U;

}

[[nodiscard]] double computeMean(std::span<const float> samples) noexcept
{
    if (samples.empty()) {
        return 0.0;
    }

    double sum = 0.0;
    for (const auto sample : samples) {
        sum += static_cast<double>(sample);
    }

    return sum / static_cast<double>(samples.size());
}

[[nodiscard]] std::size_t findStrongestPositiveZeroCrossing(std::span<const float> samples) noexcept
{
    if (samples.size() < kMinimumSamplesForCrossing) {
        return kNoCrossingIndex;
    }

    auto bestStart = kNoCrossingIndex;
    auto bestSlope = -std::numeric_limits<float>::infinity();

    for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
        const auto lhs = samples[i];
        const auto rhs = samples[i + 1];
        if (lhs <= 0.0f && rhs > 0.0f) {
            const auto slope = rhs - lhs;
            if (slope > bestSlope) {
                bestSlope = slope;
                bestStart = i + 1;
            }
        }
    }

    return bestStart;
}

[[nodiscard]] bool hasWrapAroundPositiveZeroCrossing(std::span<const float> samples) noexcept
{
    return samples.size() >= kMinimumSamplesForCrossing && samples.back() <= 0.0f &&
           samples.front() > 0.0f;
}

void subtractScalarInPlace(std::span<float> samples, double value) noexcept
{
    for (auto &sample : samples) {
        sample = static_cast<float>(static_cast<double>(sample) - value);
    }
}

}
