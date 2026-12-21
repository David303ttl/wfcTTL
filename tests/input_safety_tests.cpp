// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/preset_manager.h"
#include "core/input_limits.h"
#include "core/storage_utils.h"
#include "io/audio_file_loader.h"
#include "pipeline/settings.h"
#include "test_utils.h"
#include "wav_test_utils.h"

namespace core = david303ttl::wfcTTL::core;
namespace storage = david303ttl::wfcTTL::core::storage;

namespace {

struct InputLimitsGuard
{
    core::InputLimits saved{core::inputLimits()};
    ~InputLimitsGuard() { core::setInputLimits(saved); }
};

struct TempRoot
{
    std::filesystem::path path;
    explicit TempRoot(const wchar_t *name)
        : path(wfcttl::tests::uniqueTempRoot(std::wstring(L"input_safety_\u017C\u00F3\u0142w_") + name))
    {
    }
};

void writeBytes(const std::filesystem::path &path, const size_t count)
{
    std::ofstream stream(path, std::ios::binary);
    const std::string block(count, ' ');
    stream.write(block.data(), static_cast<std::streamsize>(block.size()));
}

}

TEST_CASE("Input safety", "[core][storage][security][app][io][settings]")
{
    const InputLimitsGuard guard;
    const TempRoot temp(L"input_safety");

    REQUIRE(storage::isValidFileName("cycle_001.wav"));
    REQUIRE(storage::isValidFileName(storage::pathToUtf8(std::filesystem::path(L"\u017B\u00F3\u0142w \u97F3.json"))));
    REQUIRE(storage::isValidFileName("console.json"));

    const std::vector<std::string> rejectedNames{
        "",        ".",   "..",       "../x",     "..\\x", "a/b",   "a\\b", "a:b",   "name:stream", "\\\\server\\share",
        "con",     "CON.json", "lpt1.wav", "nul.txt", "name.", "name ", "a\x01" "b", "a*b", "a?b",
        "a|b",     "a\"b", "a<b"};
    for (const auto &rejected : rejectedNames)
    {
        INFO(rejected);
        REQUIRE_FALSE(storage::isValidFileName(rejected));
    }
    REQUIRE_FALSE(storage::isValidFileName(std::string(256, 'a')));

    const std::filesystem::path root(L"\u0141ukasz\\library");

    const auto joined = storage::joinName(root, "group_01", core::ErrorCode::InvalidArgument);
    REQUIRE(joined);
    REQUIRE((joined.value().parent_path() == root));

    for (const auto *rejected : {"..", "..\\outside", "\\\\host\\share\\x", "aux"})
    {
        INFO(rejected);
        const auto escaped = storage::joinName(root, rejected, core::ErrorCode::StorageCommitFailed);
        REQUIRE_FALSE(escaped);
        REQUIRE(escaped.error().code == core::ErrorCode::StorageCommitFailed);
    }
    REQUIRE_FALSE(storage::joinName({}, "name", core::ErrorCode::InvalidArgument));

    const auto presetRoot = temp.path / L"presets";
    std::filesystem::create_directories(presetRoot);
    const auto victim = temp.path / L"victim.json";
    writeBytes(victim, 2);

    const david303ttl::wfcTTL::app::PresetManager presets(presetRoot);
    REQUIRE_FALSE(presets.deleteDetectionPreset("user...\\victim"));
    REQUIRE_FALSE(presets.deleteDetectionPreset("user.../victim"));
    REQUIRE(std::filesystem::exists(victim));

    core::setInputLimits(core::InputLimits{core::InputLimits::kDefaultAudioMiB, 1});

    const auto atLimit = temp.path / L"at_limit.json";
    writeBytes(atLimit, static_cast<size_t>(core::InputLimits::toBytes(1)));
    REQUIRE(storage::readUtf8Text(atLimit, core::ErrorCode::StorageCommitFailed));

    const auto overLimit = temp.path / L"over_limit.json";
    writeBytes(overLimit, static_cast<size_t>(core::InputLimits::toBytes(1)) + 1U);
    const auto rejectedMetadata = storage::readUtf8Text(overLimit, core::ErrorCode::StorageCommitFailed);
    REQUIRE_FALSE(rejectedMetadata);
    REQUIRE(rejectedMetadata.error().code == core::ErrorCode::StorageCommitFailed);
    REQUIRE(std::string(rejectedMetadata.error().message).find("metadata size limit") != std::string::npos);


    constexpr int kSourceRate = 8000;
    constexpr int kTargetRate = 192000;
    constexpr int kSourceFrames = 3'000'000;
    const std::vector<float> samples(kSourceFrames, 0.25f);
    const auto wavPath = temp.path / L"long.wav";
    REQUIRE(wfcttl::tests::writeWavSamples(wavPath, kSourceRate, samples));

    namespace io = david303ttl::wfcTTL::io;
    const io::AudioFileLoader loader;
    core::setInputLimits(core::InputLimits{256, core::InputLimits::kDefaultMetadataMiB});
    const auto rejectedAudio = loader.load(wavPath, io::DecodePolicy::importFullFile(kTargetRate));
    REQUIRE_FALSE(rejectedAudio);
    REQUIRE(rejectedAudio.error().code == core::ErrorCode::InvalidAudio);
    REQUIRE(std::string(rejectedAudio.error().message).find("audio size limit") != std::string::npos);

    const auto fileRate = loader.load(
        wavPath, io::DecodeWindow{0, io::DecodePolicy::kUnlimitedDurationSeconds, io::DecodePolicy::kFileSampleRate});
    REQUIRE(fileRate);
    REQUIRE(fileRate.value().numFrames() == kSourceFrames);

    core::setInputLimits(core::InputLimits{4096, 64});
    REQUIRE((core::inputLimits() == core::InputLimits{4096, 64}));
    core::setInputLimits(core::InputLimits{3000, 0});
    REQUIRE((core::inputLimits() == core::InputLimits{}));

    david303ttl::wfcTTL::pipeline::SettingsData data;
    data.inputLimits = core::InputLimits{512, 4};
    const auto settingsPath = temp.path / L"settings.json";

    const david303ttl::wfcTTL::pipeline::SettingsStore store;
    REQUIRE(store.save(settingsPath, data));
    const auto kept = store.load(settingsPath);
    REQUIRE(kept);
    REQUIRE((kept.value().settings.inputLimits == core::InputLimits{512, 4}));

    auto document = wfcttl::tests::readJsonFile(settingsPath);
    document.getProperty("input_limits", {}).getDynamicObject()->setProperty("audio_mib", 3000);
    REQUIRE(storage::writeUtf8NoBom(settingsPath, juce::JSON::toString(document).toStdString(),
                                    core::ErrorCode::StorageCommitFailed));
    const auto adjusted = store.load(settingsPath);
    REQUIRE(adjusted);
    REQUIRE(adjusted.value().settings.inputLimits.audioMiB == core::InputLimits::kDefaultAudioMiB);
    REQUIRE(adjusted.value().settings.inputLimits.metadataMiB == 4);
    REQUIRE_FALSE(adjusted.value().diagnostics.fields.empty());
}
