// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_AUDIO_BUFFER_H
#define DAVID303TTL_WFCTTL_CORE_AUDIO_BUFFER_H

#include <functional>
#include <span>
#include <vector>

#include "core/result.h"

namespace david303ttl::wfcTTL::core {

class AudioBuffer
{
  public:
    static Result<AudioBuffer> create(std::vector<float> samples, int sampleRate, int numChannels,
                                      int numFrames);

    [[nodiscard]] int sampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] int numChannels() const noexcept { return numChannels_; }
    [[nodiscard]] int numFrames() const noexcept { return numFrames_; }
    [[nodiscard]] float durationSeconds() const noexcept;

    [[nodiscard]] std::span<const float> channel(int channelIndex) const;
    [[nodiscard]] std::span<float> channel(int channelIndex);
    [[nodiscard]] Result<std::vector<float>> getMono(const std::function<bool()> &cancelRequested = {}) const;
    [[nodiscard]] Result<float> monoRms(const std::function<bool()> &cancelRequested = {}) const;

    [[nodiscard]] const std::vector<float> &samples() const noexcept { return samples_; }

  private:
    AudioBuffer(std::vector<float> samples, int sampleRate, int numChannels, int numFrames);

    std::vector<float> samples_;
    int sampleRate_{0};
    int numChannels_{0};
    int numFrames_{0};
};

}

#endif
