// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef WFCTTL_TESTS_TEST_UTILS_H
#define WFCTTL_TESTS_TEST_UTILS_H

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <numbers>
#include <process.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <juce_core/juce_core.h>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "test_paths.h"

namespace wfcttl::tests {

inline constexpr int kDefaultBufferSampleRate = 48000;
inline constexpr int kDigitaktFrameLenC2 = 2 * david303ttl::wfcTTL::core::constants::kDigitaktFrameLenC3;
inline constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;
inline constexpr wchar_t kNonAsciiDirName[] = L"za\u017c\u00f3\u0142\u0107_\u03a9\u03bc\u03ad\u03b3\u03b1_\u65e5\u672c";

[[nodiscard]] inline std::filesystem::path uniqueTempRoot(const std::filesystem::path &name)
{
    if (name.empty() || name.has_root_path())
    {
        throw std::invalid_argument("Test scratch directory name must be relative");
    }
    for (const auto &component : name)
    {
        if (component == "." || component == "..")
        {
            throw std::invalid_argument("Test scratch directory name must not contain dot segments");
        }
    }

    struct ProcessRoot
    {
        std::filesystem::path path{std::filesystem::path(kTestScratchRoot) /
                                   ("wfcTTL_tests_" + std::to_string(_getpid()))};
        ~ProcessRoot()
        {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    };
    static const ProcessRoot processRoot;

    const auto directory = processRoot.path / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

[[nodiscard]] inline std::filesystem::path uniqueNonAsciiTempRoot(const std::filesystem::path &suffix)
{
    return uniqueTempRoot(std::filesystem::path(kNonAsciiDirName) / suffix);
}

[[nodiscard]] inline std::vector<float> makeSine(const int periodSamples, const int cycles,
                                                 const float amplitude = 0.9f)
{
    std::vector<float> samples(static_cast<std::size_t>(periodSamples * cycles), 0.0f);
    for (std::size_t index = 0; index < samples.size(); ++index)
    {
        samples[index] = amplitude * std::sin(david303ttl::wfcTTL::core::constants::kTwoPi *
                                              static_cast<float>(index) / static_cast<float>(periodSamples));
    }
    return samples;
}

[[nodiscard]] inline david303ttl::wfcTTL::core::AudioBuffer
makeMonoBuffer(const std::vector<float> &samples, const int sampleRate = kDefaultBufferSampleRate)
{
    auto buffer = david303ttl::wfcTTL::core::AudioBuffer::create(samples, sampleRate, 1,
                                                                 static_cast<int>(samples.size()));
    if (!buffer)
    {
        throw std::runtime_error("makeMonoBuffer: AudioBuffer::create failed");
    }
    return buffer.value();
}

[[nodiscard]] inline std::string readTextFile(const std::filesystem::path &path)
{
    const auto text = david303ttl::wfcTTL::core::storage::readUtf8Text(
        path, david303ttl::wfcTTL::core::ErrorCode::StorageCommitFailed);
    if (!text)
    {
        throw std::runtime_error("readTextFile: cannot read " +
                                 david303ttl::wfcTTL::core::storage::pathToUtf8(path));
    }
    return text.value();
}

[[nodiscard]] inline juce::var readJsonFile(const std::filesystem::path &path)
{
    return juce::JSON::parse(juce::String::fromUTF8(readTextFile(path).c_str()));
}

}

#endif
