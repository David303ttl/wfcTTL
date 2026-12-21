// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"
#include "wav_test_utils.h"

#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

#include "core/constants.h"
#include "core/error.h"
#include "io/audio_file_loader.h"
#include "ui/helpers/path_helpers.h"

namespace io = david303ttl::wfcTTL::io;
namespace core = david303ttl::wfcTTL::core;

namespace {

const std::filesystem::path &periodicFixture()
{
    constexpr int kSampleRate = 48000;
    constexpr int kDurationSeconds = 30;
    constexpr double kToneHz = 73.5;
    constexpr double kAmplitude = 0.8;
    static const auto path = [] {
        std::vector<float> samples(static_cast<size_t>(kDurationSeconds) * kSampleRate);
        for (size_t frame = 0; frame < samples.size(); ++frame)
        {
            samples[frame] = static_cast<float>(
                kAmplitude * std::sin(2.0 * juce::MathConstants<double>::pi * kToneHz * static_cast<double>(frame) /
                                      kSampleRate));
        }
        const auto file = wfcttl::tests::uniqueTempRoot("loader_fixture") / L"periodic.wav";
        if (!wfcttl::tests::writeWavSamples(file, kSampleRate, samples))
        {
            throw std::runtime_error("loader fixture could not be written");
        }
        return file;
    }();
    return path;
}

void writeWithFormat(juce::AudioFormat &format, const std::filesystem::path &path,
                     const juce::AudioBuffer<float> &buffer, const int bitsPerSample)
{
    std::unique_ptr<juce::OutputStream> stream(
        david303ttl::wfcTTL::ui::helpers::juceFileFromPath(path).createOutputStream());
    REQUIRE(stream != nullptr);
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                                     .withSampleRate(core::constants::kDefaultSampleRate)
                                                     .withNumChannels(buffer.getNumChannels())
                                                     .withBitsPerSample(bitsPerSample));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples()));
}

}

TEST_CASE("AudioFileLoader decodes, windows and rejects sources", "[io][loader][window][error][content][unicode][format][multichannel]")
{
    io::AudioFileLoader loader;

    SECTION("Windows over a 30 s source decode, clamp and reject by position")
    {
        constexpr int kSampleRate = 48000;
        constexpr auto kUnlimited = io::DecodePolicy::kUnlimitedDurationSeconds;
        const auto periodic = periodicFixture();
        REQUIRE(std::filesystem::exists(periodic));

        const auto full = loader.load(periodic, io::DecodeWindow{0, kUnlimited});
        REQUIRE(full);
        REQUIRE(full.value().numFrames() == Approx(30 * kSampleRate));
        REQUIRE(full.value().sampleRate() == kSampleRate);
        REQUIRE(full.value().numChannels() == 1);
        for (const double unlimited : {0.0, -1.0})
        {
            const auto result = loader.load(periodic, io::DecodeWindow{0, unlimited});
            REQUIRE(result);
            REQUIRE(result.value().numFrames() == Approx(30 * kSampleRate));
        }
        const auto viaLibrary = loader.load(periodic, io::DecodePolicy::libraryCapped());
        REQUIRE(viaLibrary);
        REQUIRE(viaLibrary.value().numFrames() == Approx(30 * kSampleRate));
        const auto viaImport =
            loader.load(periodic, io::DecodePolicy::importFullFile(core::constants::kDefaultSampleRate));
        REQUIRE(viaImport);
        REQUIRE(viaImport.value().numFrames() == Approx(30 * kSampleRate));

        const auto capped = loader.load(periodic, io::DecodeWindow{0, 10.0});
        REQUIRE(capped);
        REQUIRE(capped.value().numFrames() == Approx(10 * kSampleRate));
        REQUIRE(capped.value().numFrames() == loader.load(periodic, 10.0).value().numFrames());
        const auto middle = loader.load(periodic, io::DecodeWindow{10 * kSampleRate, kUnlimited});
        REQUIRE(middle);
        REQUIRE(middle.value().numFrames() == Approx(20 * kSampleRate));
        const auto middleCapped = loader.load(periodic, io::DecodeWindow{10 * kSampleRate, 10.0});
        REQUIRE(middleCapped);
        REQUIRE(middleCapped.value().numFrames() == Approx(10 * kSampleRate));
        const auto nearEnd = loader.load(periodic, io::DecodeWindow{25 * kSampleRate, 10.0});
        REQUIRE(nearEnd);
        REQUIRE(nearEnd.value().numFrames() == Approx(5 * kSampleRate));
        const auto clamped = loader.load(periodic, io::DecodeWindow{25 * kSampleRate, 300.0});
        REQUIRE(clamped);
        REQUIRE(clamped.value().numFrames() == Approx(5 * kSampleRate));
        const auto lastSample = loader.load(periodic, io::DecodeWindow{30LL * kSampleRate - 1, kUnlimited});
        REQUIRE(lastSample);
        REQUIRE(lastSample.value().numFrames() == 1);
        const auto tinyCap = loader.load(periodic, io::DecodeWindow{0, 0.001});
        REQUIRE(tinyCap);
        REQUIRE(tinyCap.value().numFrames() >= 1);

        const auto first = loader.load(periodic, io::DecodeWindow{0, 1.0});
        const auto second = loader.load(periodic, io::DecodeWindow{kSampleRate, 1.0});
        REQUIRE(first);
        REQUIRE(second);
        REQUIRE(first.value().numFrames() == second.value().numFrames());
        bool foundDifference = false;
        for (size_t i = 0; i < first.value().samples().size() && i < 100 && !foundDifference; ++i)
        {
            foundDifference = std::abs(first.value().samples()[i] - second.value().samples()[i]) > 1e-6f;
        }
        REQUIRE(foundDifference);

        for (const auto window : {io::DecodeWindow{-1, kUnlimited}, io::DecodeWindow{1440000, kUnlimited},
                                  io::DecodeWindow{2000000, kUnlimited}})
        {
            const auto result = loader.load(periodic, window);
            REQUIRE_FALSE(result);
            REQUIRE(result.error().code == core::ErrorCode::InvalidAudio);
        }
        const auto emptyPath = loader.load(std::filesystem::path{}, io::DecodeWindow{0, kUnlimited});
        REQUIRE_FALSE(emptyPath);
        REQUIRE(emptyPath.error().code == core::ErrorCode::FileNotFound);
        const auto missing =
            loader.load(std::filesystem::path(L"/nonexistent/path/file.wav"), io::DecodeWindow{0, kUnlimited});
        REQUIRE_FALSE(missing);
        REQUIRE(missing.error().code == core::ErrorCode::FileNotFound);
        const auto cappedEmpty = loader.load(std::filesystem::path{});
        REQUIRE_FALSE(cappedEmpty);
        REQUIRE(cappedEmpty.error().code == core::ErrorCode::FileNotFound);

        for (const auto &copy : {wfcttl::tests::uniqueTempRoot("loader_ascii_control") / L"source.wav",
                                 wfcttl::tests::uniqueNonAsciiTempRoot("loader") /
                                     L"pr\u00f3bka_\u03a9\u03bc\u03ad\u03b3\u03b1.wav"})
        {
            std::filesystem::copy_file(periodic, copy, std::filesystem::copy_options::overwrite_existing);
            const auto result = loader.load(copy, io::DecodeWindow{0, 1.0});
            REQUIRE(result);
            REQUIRE(result.value().numFrames() == Approx(kSampleRate));
        }
    }

    SECTION("AIFF, FLAC, OGG and four-channel WAV sources decode every frame and channel")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("loader_formats");
        std::filesystem::create_directories(root);

        constexpr int kToneFrames = 24000;
        constexpr int kToneBitsPerSample = 16;
        juce::AudioBuffer<float> tone(1, kToneFrames);
        for (int frame = 0; frame < kToneFrames; ++frame)
        {
            tone.setSample(0, frame, 0.5f * std::sin(0.05f * static_cast<float>(frame)));
        }
        juce::AiffAudioFormat aiff;
        juce::FlacAudioFormat flac;
        juce::OggVorbisAudioFormat ogg;
        const std::pair<juce::AudioFormat *, const char *> formats[] = {
            {&aiff, "tone.aiff"}, {&flac, "tone.flac"}, {&ogg, "tone.ogg"}};
        for (const auto &[format, name] : formats)
        {
            INFO(name);
            writeWithFormat(*format, root / name, tone, kToneBitsPerSample);
            const auto loaded = loader.load(root / name, io::DecodeWindow{0, io::DecodePolicy::kUnlimitedDurationSeconds});
            REQUIRE(loaded);
            CHECK(loaded.value().numFrames() == kToneFrames);
            CHECK(loaded.value().sampleRate() == core::constants::kDefaultSampleRate);
        }

        constexpr int kChannelCount = 4;
        constexpr int kLevelFrames = 256;
        constexpr int kLevelBitsPerSample = 24;
        const std::vector<float> channelLevels{-0.75f, -0.25f, 0.25f, 0.75f};
        juce::AudioBuffer<float> levels(kChannelCount, kLevelFrames);
        for (int channel = 0; channel < kChannelCount; ++channel)
        {
            juce::FloatVectorOperations::fill(levels.getWritePointer(channel),
                                              channelLevels[static_cast<size_t>(channel)], kLevelFrames);
        }
        juce::WavAudioFormat wav;
        writeWithFormat(wav, root / "four_channel.wav", levels, kLevelBitsPerSample);
        const auto loaded = loader.load(root / "four_channel.wav", io::DecodeWindow{0, 0.0});
        REQUIRE(loaded);
        REQUIRE(loaded.value().numChannels() == kChannelCount);
        REQUIRE(loaded.value().numFrames() == kLevelFrames);
        for (int channel = 0; channel < kChannelCount; ++channel)
        {
            const auto samples = loaded.value().channel(channel);
            const auto expected = Approx(channelLevels[static_cast<size_t>(channel)]).margin(1.0e-6f);
            REQUIRE(samples.size() == kLevelFrames);
            CHECK(samples.front() == expected);
            CHECK(samples[kLevelFrames / 2] == expected);
            CHECK(samples.back() == expected);
        }
    }
}
