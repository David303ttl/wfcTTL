// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "real_audio_fixtures.h"

#include "core/error.h"
#include "test_paths.h"

namespace david303ttl::wfcTTL::tests::fixtures {

std::filesystem::path scwsWavPath()
{
    return wfcttl::tests::kScwsWavPath;
}

core::Result<core::AudioBuffer> loadScwsWav(const io::DecodeWindow &window)
{
    const auto path = scwsWavPath();
    if (!std::filesystem::exists(path))
    {
        return core::makeError(core::ErrorCode::FileNotFound);
    }

    io::AudioFileLoader loader;
    auto decoded = loader.load(path, window);
    if (!decoded)
    {
        return decoded.error();
    }
    if (decoded.value().numFrames() <= 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }
    return decoded;
}

}
