// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "processing/scanner_engine.h"

namespace david303ttl::wfcTTL::processing {

namespace {
constexpr int kMinPositive = 1;
}

core::Result<ScanSummary> ScannerEngine::scan(const core::AudioBuffer &buffer,
                                              const std::filesystem::path &sourcePath) const
{
    if (sourcePath.empty() || buffer.sampleRate() < kMinPositive || buffer.numChannels() < kMinPositive ||
        buffer.numFrames() < kMinPositive)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    ScanSummary summary;
    summary.sampleRate = buffer.sampleRate();
    summary.channels = buffer.numChannels();
    summary.frames = buffer.numFrames();
    summary.durationSeconds = buffer.durationSeconds();
    return summary;
}

}
