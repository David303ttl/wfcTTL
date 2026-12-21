// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "core/constants.h"
#include "dsp/loop_conditioning.h"
#include "dsp_test_utils.h"

namespace constants = david303ttl::wfcTTL::core::constants;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace test_utils = wfcttl::tests;

TEST_CASE("Loop conditioning", "[loop_conditioning][phase_align][normalize][extract]")
{
    std::vector<float> sine = test_utils::generateSine(440.0f, test_utils::kDefaultTestSampleRate, 1024U, 0.0f);
    REQUIRE(dsp::phaseAlignInPlace(sine));
    REQUIRE(sine[1] > 0.0f);
    REQUIRE(std::abs(sine[0]) < 0.1f);

    const size_t periodSamples = 100;
    const float frequency = 48000.0f / static_cast<float>(periodSamples);
    std::vector<float> periodic = test_utils::generateSine(
        frequency, test_utils::kDefaultTestSampleRate, periodSamples * 2, -wfcttl::tests::kHalfPi);
    const std::vector<float> original = periodic;
    REQUIRE(dsp::phaseAlignInPlace(periodic));
    size_t bestCrossingIndex = 0;
    float bestSlope = -std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < original.size() - 1; ++i)
    {
        if (original[i] <= 0.0f && original[i + 1] > 0.0f)
        {
            const float slope = original[i + 1] - original[i];
            if (slope > bestSlope)
            {
                bestSlope = slope;
                bestCrossingIndex = i + 1;
            }
        }
    }
    REQUIRE(periodic[0] == Approx(original[bestCrossingIndex]).margin(1.0e-4f));

    std::vector<float> peaked{-0.25f, 0.25f, -0.5f, 1.25f, -0.1f, 0.8f};
    const auto peakedRotation = dsp::phaseAlignInPlace(peaked);
    REQUIRE(peakedRotation);
    REQUIRE(peakedRotation.value() == 3U);
    REQUIRE(peaked[0] == Approx(1.25f).margin(1.0e-6f));
    REQUIRE(peaked[1] == Approx(-0.1f).margin(1.0e-6f));

    std::vector<float> negativeStart(100);
    for (size_t i = 0; i < negativeStart.size(); ++i)
    {
        negativeStart[i] = -std::cos(static_cast<float>(i) / 100.0f * constants::kPi);
    }
    REQUIRE(dsp::phaseAlignInPlace(negativeStart));
    REQUIRE(negativeStart[1] > 0.0f);

    std::vector<float> harmonic(200);
    for (size_t i = 0; i < harmonic.size(); ++i)
    {
        const float t = static_cast<float>(i) / 48000.0f;
        harmonic[i] = 0.3f * std::sin(constants::kTwoPi * 440.0f * t) + 1.0f * std::sin(constants::kTwoPi * 880.0f * t);
    }
    REQUIRE(dsp::phaseAlignInPlace(harmonic));
    REQUIRE(harmonic[0] >= -1.0e-6f);
    REQUIRE(harmonic[1] > 0.0f);

    std::vector<float> unavailable(100, 0.5f);
    for (size_t i = 0; i < unavailable.size(); ++i)
    {
        unavailable[i] += 0.1f * std::sin(static_cast<float>(i) * 0.1f);
    }
    REQUIRE_FALSE(dsp::phaseAlignInPlace(unavailable));
    std::vector<float> tooShort = {0.5f};
    REQUIRE_FALSE(dsp::phaseAlignInPlace(tooShort));

    for (const auto &input : {std::vector<float>{0.25f, 0.5f, 0.75f, 0.5f, 0.25f},
                              std::vector<float>{-0.2f, -0.5f, -0.8f, -0.5f, -0.2f},
                              std::vector<float>{0.3f, -0.6f, 0.2f, -0.6f, 0.3f}})
    {
        auto output = input;
        dsp::normalizePeakInPlace(output);
        REQUIRE(test_utils::computePeak(output) == Approx(1.0f).margin(1.0e-6f));
    }

    std::vector<float> silent(100, 0.0f);
    dsp::normalizePeakInPlace(silent);
    REQUIRE(std::all_of(silent.begin(), silent.end(), [](float s) { return s == 0.0f; }));

    std::vector<float> epsilon = {0.0f, constants::kEpsilon, 0.0f};
    dsp::normalizePeakInPlace(epsilon);
    REQUIRE(epsilon == std::vector<float>{0.0f, constants::kEpsilon, 0.0f});

    std::vector<float> subEpsilon = {0.0f, 1.0e-12f, 0.0f};
    dsp::normalizePeakInPlace(subEpsilon);
    REQUIRE(subEpsilon == std::vector<float>{0.0f, 1.0e-12f, 0.0f});

    std::vector<float> source;
    for (int period = 0; period < 3; ++period)
    {
        source.insert(source.end(), 8, 1.0f);
        source.insert(source.end(), 8, -1.0f);
    }
    REQUIRE(dsp::extractLoop(source, 16, 32) ==
            std::vector<float>(source.begin() + 16, source.begin() + 32));

    constexpr int kPeriod = 100;
    constexpr float kDriftPerSample = 0.0025f;
    std::vector<float> drifting(static_cast<size_t>(kPeriod * 3));
    for (size_t index = 0; index < drifting.size(); ++index)
    {
        drifting[index] =
            std::sin(constants::kTwoPi * static_cast<float>(index) / static_cast<float>(kPeriod)) +
            kDriftPerSample * static_cast<float>(index);
    }
    const auto loop = dsp::extractLoop(drifting, kPeriod, 2 * kPeriod);
    REQUIRE(loop.size() == static_cast<size_t>(kPeriod));
    REQUIRE(loop.front() == drifting[kPeriod]);
    const auto sourceStep = drifting[2 * kPeriod] - drifting[2 * kPeriod - 1];
    REQUIRE((loop.front() - loop.back()) == Approx(sourceStep).margin(2.0f * kDriftPerSample));

    const std::vector<float> small{0.0f, 0.5f, 0.9f, 0.4f};
    REQUIRE(dsp::extractLoop(small, 1, 4) == std::vector<float>{0.5f, 0.9f, 0.4f});
    REQUIRE(dsp::extractLoop(small, -3, 99) == small);
    REQUIRE(dsp::extractLoop(small, 3, 1).empty());
}
