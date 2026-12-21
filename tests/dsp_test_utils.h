// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef WFCTTL_TESTS_DSP_TEST_UTILS_H
#define WFCTTL_TESTS_DSP_TEST_UTILS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "core/constants.h"
#include "test_utils.h"
#include "dsp/loop_conditioning.h"
#include "dsp/loop_preparation.h"
#include "dsp/signal_primitives.h"

namespace wfcttl::tests {

inline constexpr float kDefaultTestSampleRate = 48000.0f;
inline constexpr float kDefaultTestFrequencyHz = 100.0f;

inline std::vector<float> generateSine(float frequency,
                                       float sampleRate,
                                       std::size_t numSamples,
                                       float phaseOffset = 0.0f,
                                       float dcOffset = 0.0f)
{
    std::vector<float> result(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        const float t = static_cast<float>(i) / sampleRate;
        result[i] = std::sin(david303ttl::wfcTTL::core::constants::kTwoPi * frequency * t +
                             phaseOffset) +
                    dcOffset;
    }
    return result;
}

inline double computeMean(const std::vector<float>& samples)
{
    return david303ttl::wfcTTL::dsp::signal_primitives::computeMean(samples);
}

inline float computePeak(const std::vector<float>& samples)
{
    float peak = 0.0f;
    for (const float sample : samples) {
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

inline bool areBitIdentical(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}

inline david303ttl::wfcTTL::dsp::LoopPreparationConfig makeDefaultConfig()
{
    auto config = david303ttl::wfcTTL::dsp::LoopPreparationConfig{};
    config.sourceSampleRate = david303ttl::wfcTTL::core::constants::kDefaultSampleRate;
    config.targetSampleRate = david303ttl::wfcTTL::core::constants::kDefaultSampleRate;
    config.targetFrameLength = david303ttl::wfcTTL::core::constants::kDigitaktFrameLenC3;
    config.phaseAlign = true;
    config.removeDc = true;
    config.resamplerPolicy =
        david303ttl::wfcTTL::exporting::ResamplerPolicy::HighQualityBandlimited;
    return config;
}

inline std::vector<float> makeSineWithPositiveZeroCrossing(std::size_t numSamples)
{
    return generateSine(kDefaultTestFrequencyHz,
                        kDefaultTestSampleRate,
                        numSamples,
                        -kHalfPi);
}

}

#endif
