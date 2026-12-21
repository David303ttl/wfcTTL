// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "dsp/cycle_similarity.h"
#include "dsp/primitives.h"
#include "dsp/signal_primitives.h"

namespace core = david303ttl::wfcTTL::core;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace signal_primitives = david303ttl::wfcTTL::dsp::signal_primitives;

namespace {

std::vector<float> makeCycle(const std::size_t length, const int harmonic, const float amplitude = 1.0f,
                             const float offset = 0.0f, const float startPhase = 0.0f)
{
    std::vector<float> samples(length);
    for (std::size_t index = 0; index < length; ++index)
    {
        const auto phase =
            startPhase + core::constants::kTwoPi * static_cast<float>(index) / static_cast<float>(length);
        samples[index] = offset + amplitude * (std::sin(phase) + 0.5f * std::sin(static_cast<float>(harmonic) * phase));
    }
    return samples;
}

}

TEST_CASE("DSP primitives", "[dsp][similarity]")
{
    const auto reference = dsp::makeCycleShape(makeCycle(437U, 3));
    for (const auto &same : {makeCycle(437U, 3), makeCycle(437U, 3, 0.2f), makeCycle(437U, 3, 1.0f, 0.4f),
                             makeCycle(874U, 3), makeCycle(131U, 3), makeCycle(437U, 3, 1.0f, 0.0f, 2.0f)})
    {
        CHECK(dsp::cycleSimilarity(reference, dsp::makeCycleShape(same)) > 0.999f);
    }

    const auto seventh = dsp::makeCycleShape(makeCycle(437U, 7));
    CHECK(dsp::cycleSimilarity(reference, seventh) == Approx(0.8f).margin(0.01f));
    const auto silence = dsp::makeCycleShape(std::vector<float>(437U, 0.25f));
    CHECK(dsp::cycleSimilarity(reference, silence) == 0.0f);
    CHECK(dsp::cycleSimilarity(reference, dsp::makeCycleShape({})) == 0.0f);

    dsp::WorkBuffer workBuffer;
    const dsp::Dispatch dispatch{false, false, dsp::SimdBackend::Scalar};
    const std::array<float, 4> input{0.5f, 1.5f, 1.5f, 2.5f};

    const auto centered = dsp::removeDcOffset(input, workBuffer, dispatch);
    REQUIRE(centered);
    REQUIRE(centered.value()[0] == Approx(-1.0f));
    REQUIRE(centered.value()[3] == Approx(1.0f));

    const auto runtimeDispatch = dsp::makeDispatch(false);
    const auto rms = dsp::computeRms(std::array<float, 4>{1.0f, -1.0f, 1.0f, -1.0f}, runtimeDispatch);
    REQUIRE(rms);
    REQUIRE(rms.value() == Approx(1.0f));
    std::vector<float> planar(12000, 0.25f);
    auto buffer = core::AudioBuffer::create(planar, 48000, 1, static_cast<int>(planar.size()));
    REQUIRE(buffer);
    const auto bufferRms = dsp::computeRms(buffer.value(), workBuffer, runtimeDispatch);
    REQUIRE(bufferRms);
    REQUIRE(bufferRms.value() == Approx(0.25f));

    const std::array<float, 7> wave{-1.0f, -0.5f, 0.25f, 1.0f, 0.25f, -0.25f, -1.0f};
    const auto basic = dsp::findZeroCrossings(wave, {dsp::ZeroCrossingDirection::Both, false, 0.0f});
    REQUIRE(basic);
    REQUIRE(basic.value() == std::vector<int>({1, 4}));
    const auto positiveOnly = dsp::findZeroCrossings(wave, {dsp::ZeroCrossingDirection::Positive, true, 0.1f});
    REQUIRE(positiveOnly);
    REQUIRE(positiveOnly.value() == std::vector<int>({2}));
    const auto invalid = dsp::findZeroCrossings(std::array<float, 2>{0.0f, std::numeric_limits<float>::infinity()});
    REQUIRE_FALSE(invalid);
    REQUIRE(core::toString(invalid.error().code) == "INVALID_AUDIO");

    const std::array<float, 4> meanInput{1.0f, 2.0f, 3.0f, 4.0f};
    REQUIRE(signal_primitives::computeMean(meanInput) == Approx(2.5));
    REQUIRE(signal_primitives::computeMean(std::span<const float>{}) == Approx(0.0));
    const std::vector<float> noCrossing{-1.0f, -0.5f, -0.25f};
    REQUIRE(signal_primitives::findStrongestPositiveZeroCrossing(noCrossing) == 0U);
    REQUIRE(signal_primitives::findStrongestPositiveZeroCrossing(std::array<float, 1>{0.5f}) == 0U);
    const std::vector<float> crossings{-0.25f, 0.25f, -0.5f, 1.25f, -0.1f, 0.8f};
    REQUIRE(signal_primitives::findStrongestPositiveZeroCrossing(crossings) == 3U);
    std::vector<float> shifted{1.0f, 2.0f, 3.0f};
    signal_primitives::subtractScalarInPlace(shifted, 1.5f);
    REQUIRE(shifted == std::vector<float>{-0.5f, 0.5f, 1.5f});
}
