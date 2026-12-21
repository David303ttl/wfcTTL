// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/loop_conditioning.h"
#include "dsp/signal_primitives.h"

#include <algorithm>
#include <cmath>

#include "core/constants.h"

namespace david303ttl::wfcTTL::dsp {

using david303ttl::wfcTTL::core::Error;
using david303ttl::wfcTTL::core::ErrorCode;
using david303ttl::wfcTTL::core::Result;

namespace constants = david303ttl::wfcTTL::core::constants;
namespace signal_primitives_ns = david303ttl::wfcTTL::dsp::signal_primitives;

namespace {

constexpr int kMinimumFrameSamples = 2;

}

std::vector<float> extractLoop(const std::span<const float> source, const int startSample, const int endSample)
{
    const auto sourceLength = static_cast<int>(source.size());
    const auto start = std::clamp(startSample, 0, sourceLength);
    const auto end = std::clamp(endSample, start, sourceLength);
    std::vector<float> loop(source.begin() + start, source.begin() + end);
    if (loop.empty() || end >= sourceLength)
    {
        return loop;
    }

    const auto mismatch = source[static_cast<size_t>(end)] - loop.front();
    const auto step = mismatch / static_cast<float>(loop.size());
    for (size_t index = 0; index < loop.size(); ++index)
    {
        loop[index] -= step * static_cast<float>(index);
    }
    return loop;
}

Result<size_t> phaseAlignInPlace(std::span<float> samples)
{
    if (samples.empty()) {
        return Error{ErrorCode::InvalidAudio, "Input span is empty"};
    }

    if (static_cast<int>(samples.size()) < kMinimumFrameSamples) {
        return Error{ErrorCode::AudioTooShort, "Insufficient samples for phase alignment"};
    }

    const auto bestStart = signal_primitives_ns::findStrongestPositiveZeroCrossing(samples);

    if (bestStart == 0 && !signal_primitives_ns::hasWrapAroundPositiveZeroCrossing(samples)) {
        return Error{ErrorCode::InvalidAudio, "No positive zero crossing found"};
    }

    if (bestStart > 0U) {
        std::rotate(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(bestStart),
                    samples.end());
    }

    return bestStart;
}

void normalizePeakInPlace(std::span<float> samples)
{
    if (samples.empty()) {
        return;
    }

    auto peak = 0.0f;
    for (const auto sample : samples) {
        peak = std::max(peak, std::abs(sample));
    }

    if (peak <= constants::kEpsilon) {
        return;
    }

    const auto invPeak = 1.0f / peak;
    for (auto &sample : samples) {
        sample *= invPeak;
    }
}

}
