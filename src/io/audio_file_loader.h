// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_IO_AUDIO_FILE_LOADER_H
#define DAVID303TTL_WFCTTL_IO_AUDIO_FILE_LOADER_H

#include <cstdint>
#include <filesystem>

#include "core/audio_buffer.h"
#include "core/result.h"

namespace david303ttl::wfcTTL::io {

namespace DecodePolicy {
    constexpr double kUnlimitedDurationSeconds = 0.0;
    constexpr double kDefaultCappedDurationSeconds = 30.0;
    constexpr int kFileSampleRate = 0;
}

struct DecodeWindow
{
    int64_t startSample{0};
    double maxDurationSeconds{DecodePolicy::kDefaultCappedDurationSeconds};
    int targetSampleRate{DecodePolicy::kFileSampleRate};
};

namespace DecodePolicy {
    [[nodiscard]] inline DecodeWindow importFullFile(const int processingSampleRate) noexcept
    {
        return DecodeWindow{0, kUnlimitedDurationSeconds, processingSampleRate};
    }

    [[nodiscard]] inline DecodeWindow libraryCapped() noexcept
    {
        return DecodeWindow{0, kDefaultCappedDurationSeconds, kFileSampleRate};
    }
}

class AudioFileLoader
{
  public:
    [[nodiscard]] core::Result<core::AudioBuffer> load(const std::filesystem::path& path,
                                                       const DecodeWindow& window) const;

    [[nodiscard]] core::Result<core::AudioBuffer> load(const std::filesystem::path& path,
                                                       double maxAnalysisDurationSeconds =
                                                           DecodePolicy::kDefaultCappedDurationSeconds) const;
};

}

#endif
