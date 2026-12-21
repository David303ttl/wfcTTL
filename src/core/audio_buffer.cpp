// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/audio_buffer.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "core/constants.h"

namespace david303ttl::wfcTTL::core {

namespace {
constexpr int kMonoChannelCount = 1;
constexpr float kAudioMinSample = -1.0f;
constexpr float kAudioMaxSample = 1.0f;
constexpr int kMonoCopyChunkFrames = 65536;

template <typename SampleType>
std::span<SampleType> channelSpan(SampleType *data, const int numChannels, const int numFrames,
                                  const int channelIndex)
{
    if (channelIndex < 0 || channelIndex >= numChannels)
    {
        return {};
    }

    const auto offset = static_cast<size_t>(channelIndex) * static_cast<size_t>(numFrames);
    return std::span<SampleType>(data + offset, static_cast<size_t>(numFrames));
}

Result<float> computeRmsScalar(std::span<const float> samples,
                               const std::function<bool()> &cancelRequested)
{
    if (samples.empty())
    {
        return 0.0f;
    }

    double sumSquares = 0.0;
    for (size_t start = 0U; start < samples.size(); start += static_cast<size_t>(kMonoCopyChunkFrames))
    {
        if (cancelRequested && cancelRequested())
        {
            return makeError(ErrorCode::OperationCancelled);
        }

        const auto end = std::min(samples.size(), start + static_cast<size_t>(kMonoCopyChunkFrames));
        for (size_t index = start; index < end; ++index)
        {
            const auto sample = samples[index];
            if (!std::isfinite(sample))
            {
                return makeError(ErrorCode::InvalidAudio);
            }

            sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
        }
    }

    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(samples.size())));
}

}

AudioBuffer::AudioBuffer(std::vector<float> samples, const int sampleRate, const int numChannels,
                         const int numFrames)
    : samples_(std::move(samples)), sampleRate_(sampleRate), numChannels_(numChannels),
      numFrames_(numFrames)
{
}

Result<AudioBuffer> AudioBuffer::create(std::vector<float> samples, const int sampleRate,
                                        const int numChannels, const int numFrames)
{
    if (sampleRate <= 0 || numChannels <= 0 || numFrames <= 0)
    {
        return makeError(ErrorCode::InvalidAudio);
    }

    if (samples.size() != static_cast<size_t>(numChannels) * static_cast<size_t>(numFrames))
    {
        return makeError(ErrorCode::InvalidAudio);
    }

    for (auto &sample : samples)
    {
        if (!std::isfinite(sample))
        {
            return makeError(ErrorCode::InvalidAudio);
        }

        sample = std::clamp(sample, kAudioMinSample, kAudioMaxSample);
    }

    return AudioBuffer(std::move(samples), sampleRate, numChannels, numFrames);
}

float AudioBuffer::durationSeconds() const noexcept
{
    return static_cast<float>(numFrames_) / static_cast<float>(sampleRate_);
}

std::span<const float> AudioBuffer::channel(const int channelIndex) const
{
    return channelSpan(samples_.data(), numChannels_, numFrames_, channelIndex);
}

std::span<float> AudioBuffer::channel(const int channelIndex)
{
    return channelSpan(samples_.data(), numChannels_, numFrames_, channelIndex);
}

Result<std::vector<float>> AudioBuffer::getMono(const std::function<bool()> &cancelRequested) const
{
    if (cancelRequested && cancelRequested())
    {
        return makeError(ErrorCode::OperationCancelled);
    }

    if (numChannels_ == kMonoChannelCount)
    {
        std::vector<float> mono(static_cast<size_t>(numFrames_));
        for (int start = 0; start < numFrames_; start += kMonoCopyChunkFrames)
        {
            if (cancelRequested && cancelRequested())
            {
                return makeError(ErrorCode::OperationCancelled);
            }
            const auto end = std::min(numFrames_, start + kMonoCopyChunkFrames);
            std::copy(samples_.begin() + start, samples_.begin() + end, mono.begin() + start);
        }
        return mono;
    }

    std::vector<float> mono(static_cast<size_t>(numFrames_), core::constants::kZeroFloat);
    const auto scale = kAudioMaxSample / static_cast<float>(numChannels_);

    for (int frameStart = 0; frameStart < numFrames_; frameStart += kMonoCopyChunkFrames)
    {
        if (cancelRequested && cancelRequested())
        {
            return makeError(ErrorCode::OperationCancelled);
        }
        const auto frameEnd = std::min(numFrames_, frameStart + kMonoCopyChunkFrames);
        for (int channelIndex = 0; channelIndex < numChannels_; ++channelIndex)
        {
            const auto source = channel(channelIndex);
            for (int frameIndex = frameStart; frameIndex < frameEnd; ++frameIndex)
            {
                mono[static_cast<size_t>(frameIndex)] += source[static_cast<size_t>(frameIndex)] * scale;
            }
        }
    }

    return mono;
}

Result<float> AudioBuffer::monoRms(const std::function<bool()> &cancelRequested) const
{
    if (cancelRequested && cancelRequested())
    {
        return makeError(ErrorCode::OperationCancelled);
    }

    if (durationSeconds() < constants::kMinInputDurationSeconds)
    {
        return makeError(ErrorCode::AudioTooShort);
    }

    const auto mono = getMono(cancelRequested);
    if (!mono)
    {
        return mono.error();
    }

    const auto rms = computeRmsScalar(mono.value(), cancelRequested);
    if (!rms)
    {
        return rms.error();
    }

    if (rms.value() < constants::kMinInputRms)
    {
        return makeError(ErrorCode::InputTooSilent);
    }

    return rms.value();
}

}
