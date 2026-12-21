// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_TESTS_REAL_AUDIO_FIXTURES_H
#define DAVID303TTL_WFCTTL_TESTS_REAL_AUDIO_FIXTURES_H

#include <filesystem>

#include "core/audio_buffer.h"
#include "core/result.h"
#include "io/audio_file_loader.h"

namespace david303ttl::wfcTTL::tests::fixtures {

[[nodiscard]] std::filesystem::path scwsWavPath();
[[nodiscard]] inline io::DecodeWindow first30Seconds() noexcept { return io::DecodeWindow{0, 30.0}; }
[[nodiscard]] core::Result<core::AudioBuffer> loadScwsWav(const io::DecodeWindow &window);
}

#endif
