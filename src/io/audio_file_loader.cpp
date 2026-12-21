// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "io/audio_file_loader.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <span>

#include <juce_audio_formats/juce_audio_formats.h>

#include "core/constants.h"
#include "core/error.h"
#include "core/input_limits.h"
#include "dsp/resampler.h"

namespace david303ttl::wfcTTL::io {

namespace {
constexpr int kMinimumPositiveCount = 1;
constexpr double kMinDecodedFrames = 1.0;

}

core::Result<core::AudioBuffer> AudioFileLoader::load(const std::filesystem::path& path,
                                                      const DecodeWindow& window) const
{
    if (path.empty())
    {
        return core::makeError(core::ErrorCode::FileNotFound);
    }

    if (window.startSample < 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    const auto nativePath = path.wstring();
    const juce::File inputFile{juce::String(nativePath.c_str())};
    if (!inputFile.existsAsFile())
    {
        return core::makeError(core::ErrorCode::FileNotFound);
    }

    auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(inputFile));
    if (!reader)
    {
        return core::makeError(core::ErrorCode::UnsupportedFormat);
    }

    if (reader->lengthInSamples <= 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    const auto totalSamples = std::min<int64_t>(reader->lengthInSamples,
                                                static_cast<int64_t>(std::numeric_limits<int>::max()));

    if (window.startSample >= totalSamples)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    const auto availableSamples = totalSamples - window.startSample;

    int64_t samplesToDecode = availableSamples;
    if (window.maxDurationSeconds > 0.0)
    {
        const auto maxFramesByDuration = static_cast<int64_t>(
            std::llround(std::max(kMinDecodedFrames, reader->sampleRate * window.maxDurationSeconds)));
        samplesToDecode = std::min<int64_t>(availableSamples, maxFramesByDuration);
    }

    const auto frameCount = static_cast<int>(samplesToDecode);
    const auto channelCount = std::max(kMinimumPositiveCount, static_cast<int>(reader->numChannels));

    if (!core::constants::isSupportedSampleRate(reader->sampleRate))
    {
        return core::Error{core::ErrorCode::UnsupportedFormat, "The file's sample rate is outside 8-192 kHz."};
    }
    const auto sourceSampleRate = static_cast<int>(std::lround(reader->sampleRate));
    const auto targetSampleRate =
        window.targetSampleRate == DecodePolicy::kFileSampleRate ? sourceSampleRate : window.targetSampleRate;
    if (!core::constants::isSupportedSampleRate(targetSampleRate))
    {
        return core::makeError(core::ErrorCode::InvalidArgument);
    }

    const auto targetRateFrames =
        static_cast<long double>(frameCount) * targetSampleRate / static_cast<long double>(sourceSampleRate);
    const auto decodedBytes = std::max<long double>(frameCount, targetRateFrames) * channelCount * sizeof(float);
    if (decodedBytes > static_cast<long double>(core::InputLimits::toBytes(core::inputLimits().audioMiB)))
    {
        return core::Error{core::ErrorCode::InvalidAudio,
                           "Decoded audio is larger than the audio size limit set on the Settings tab."};
    }

    juce::AudioBuffer<float> temp(channelCount, frameCount);
    if (!reader->read(temp.getArrayOfWritePointers(),
                      channelCount,
                      static_cast<juce::int64>(window.startSample),
                      frameCount))
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    std::vector<float> planar;
    int outputFrameCount = frameCount;
    for (int channelIndex = 0; channelIndex < channelCount; ++channelIndex)
    {
        const std::span<const float> channel(temp.getReadPointer(channelIndex), static_cast<size_t>(frameCount));
        const auto converted = dsp::resampleBandlimited(channel, sourceSampleRate, targetSampleRate);
        outputFrameCount = static_cast<int>(converted.size());
        planar.insert(planar.end(), converted.begin(), converted.end());
    }

    return core::AudioBuffer::create(std::move(planar), targetSampleRate, channelCount, outputFrameCount);
}

core::Result<core::AudioBuffer> AudioFileLoader::load(const std::filesystem::path& path,
                                                      const double maxAnalysisDurationSeconds) const
{
    const DecodeWindow window{0, maxAnalysisDurationSeconds};
    return load(path, window);
}

}
