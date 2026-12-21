// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PROCESSING_SCANNER_ENGINE_H
#define DAVID303TTL_WFCTTL_PROCESSING_SCANNER_ENGINE_H

#include <filesystem>

#include "core/audio_buffer.h"
#include "core/result.h"

namespace david303ttl::wfcTTL::processing {

struct ScanSummary
{
    int sampleRate{0};
    int channels{0};
    int frames{0};
    float durationSeconds{0.0f};
};

class ScannerEngine
{
  public:
    [[nodiscard]] core::Result<ScanSummary> scan(const core::AudioBuffer &buffer,
                                                  const std::filesystem::path &sourcePath) const;
};

}

#endif
