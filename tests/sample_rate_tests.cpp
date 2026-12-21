// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <cmath>
#include <numbers>
#include <vector>

#include "core/constants.h"
#include "dsp/resampler.h"
#include "io/audio_file_loader.h"
#include "test_utils.h"
#include "wav_test_utils.h"

namespace constants = david303ttl::wfcTTL::core::constants;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace io = david303ttl::wfcTTL::io;

namespace {

[[nodiscard]] std::vector<float> sine(const double frequency, const int sampleRate, const int count)
{
    std::vector<float> samples(static_cast<size_t>(count));
    for (int index = 0; index < count; ++index)
    {
        samples[static_cast<size_t>(index)] =
            static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * frequency * index / sampleRate));
    }
    return samples;
}

[[nodiscard]] double maxErrorAgainstSine(const std::vector<float> &samples, const double frequency, const int sampleRate)
{
    const auto margin = samples.size() / 10U;
    double worst = 0.0;
    for (auto index = margin; index + margin < samples.size(); ++index)
    {
        const auto ideal = 0.5 * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(index) / sampleRate);
        worst = std::max(worst, std::abs(static_cast<double>(samples[index]) - ideal));
    }
    return worst;
}

[[nodiscard]] double rmsAwayFromEdges(const std::vector<float> &samples)
{
    const auto margin = samples.size() / 10U;
    double sum = 0.0;
    size_t count = 0;
    for (auto index = margin; index + margin < samples.size(); ++index, ++count)
    {
        sum += static_cast<double>(samples[index]) * samples[index];
    }
    return std::sqrt(sum / static_cast<double>(count));
}

}

TEST_CASE("Sample rate conversion", "[dsp][resampler][core][sample-rate][io][loader]")
{
    const auto input = sine(1000.0, 44100, 44100);

    const auto up = dsp::resampleBandlimited(input, 44100, 48000);
    REQUIRE(up.size() == 48000U);
    REQUIRE(maxErrorAgainstSine(up, 1000.0, 48000) < 2.0e-3);

    const auto down = dsp::resampleBandlimited(input, 44100, 22050);
    REQUIRE(down.size() == 22050U);
    REQUIRE(maxErrorAgainstSine(down, 1000.0, 22050) < 2.0e-3);

    REQUIRE(dsp::resampleBandlimited(input, 44100, 44100) == input);
    REQUIRE(dsp::resampleBandlimited({}, 44100, 48000).empty());
    REQUIRE(dsp::resampleBandlimited(input, 0, 48000).empty());

    const auto aboveNyquist = dsp::resampleBandlimited(sine(30000.0, 96000, 96000), 96000, 48000);
    REQUIRE(rmsAwayFromEdges(aboveNyquist) < 1.0e-3);

    REQUIRE(constants::resolveProcessingSampleRate(96000.0) == 96000);
    REQUIRE(constants::resolveProcessingSampleRate(44100.0) == 44100);
    REQUIRE(constants::resolveProcessingSampleRate(0.0) == constants::kDefaultSampleRate);
    REQUIRE(constants::resolveProcessingSampleRate(384000.0) == constants::kDefaultSampleRate);
    REQUIRE(constants::scaleCycleLength(2048, 96000) == 4096);
    REQUIRE(constants::scaleCycleLength(64, 8000) == 11);

    const auto root = wfcttl::tests::uniqueTempRoot("loader_sample_rate");
    const auto path = root / "tone_44k.wav";
    REQUIRE(wfcttl::tests::writeWavSamples(path, 44100, sine(440.0, 44100, 44100)));
    const io::AudioFileLoader loader;

    const auto converted = loader.load(path, io::DecodePolicy::importFullFile(96000));
    REQUIRE(converted);
    REQUIRE(converted.value().sampleRate() == 96000);
    REQUIRE(converted.value().numFrames() == 96000);

    const auto native = loader.load(path, io::DecodePolicy::libraryCapped());
    REQUIRE(native);
    REQUIRE(native.value().sampleRate() == 44100);
    REQUIRE(native.value().numFrames() == 44100);

    REQUIRE_FALSE(loader.load(path, io::DecodePolicy::importFullFile(4000)));

    const auto lowRatePath = root / "tone_4k.wav";
    REQUIRE(wfcttl::tests::writeWavSamples(lowRatePath, 4000, sine(100.0, 4000, 4000)));
    const auto rejected = loader.load(lowRatePath, io::DecodePolicy::importFullFile(48000));
    REQUIRE_FALSE(rejected);
    REQUIRE(rejected.error().code == david303ttl::wfcTTL::core::ErrorCode::UnsupportedFormat);
}
