// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef WFCTTL_TESTS_WAV_TEST_UTILS_H
#define WFCTTL_TESTS_WAV_TEST_UTILS_H

#include <filesystem>
#include <memory>
#include <span>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include "ui/helpers/path_helpers.h"

namespace wfcttl::tests {

[[nodiscard]] inline bool writeWavSamples(const std::filesystem::path &path, const int sampleRate,
                                          const std::span<const float> samples)
{
    constexpr int kChannelCount = 1;
    constexpr int kBitsPerSample = 16;
    if (sampleRate <= 0 || samples.empty())
    {
        return false;
    }

    const int totalFrames = static_cast<int>(samples.size());
    juce::AudioBuffer<float> buffer(kChannelCount, totalFrames);
    for (int frame = 0; frame < totalFrames; ++frame)
    {
        buffer.setSample(0, frame, samples[static_cast<size_t>(frame)]);
    }

    juce::WavAudioFormat wav;
    juce::File outputFile = david303ttl::wfcTTL::ui::helpers::juceFileFromPath(path);
    outputFile.deleteFile();

    std::unique_ptr<juce::OutputStream> stream(outputFile.createOutputStream());
    if (stream == nullptr)
    {
        return false;
    }

    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                                  .withSampleRate(static_cast<double>(sampleRate))
                                                  .withNumChannels(kChannelCount)
                                                  .withBitsPerSample(kBitsPerSample));
    if (writer == nullptr)
    {
        return false;
    }

    return writer->writeFromAudioSampleBuffer(buffer, 0, totalFrames);
}

}

#endif
