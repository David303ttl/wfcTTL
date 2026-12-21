// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "memory_test_utils.h"
#include "test_utils.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <span>
#include <string>
#include <vector>

#include "core/constants.h"
#include "core/error.h"
#include "detection/detector.h"
#include "io/audio_file_loader.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library_index.h"
#include "pipeline/orchestrator.h"
#include "real_audio_fixtures.h"
#include "real_audio_test_defaults.h"

namespace core = david303ttl::wfcTTL::core;
namespace detection = david303ttl::wfcTTL::detection;
namespace io = david303ttl::wfcTTL::io;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace library = david303ttl::wfcTTL::pipeline::library;
namespace selection = david303ttl::wfcTTL::selection;
namespace fixtures = david303ttl::wfcTTL::tests::fixtures;
namespace defaults = david303ttl::wfcTTL::tests::defaults;

namespace {

constexpr int kMalformedHeaderBytes = 64;
constexpr int kWavRiffOffset = 0;
constexpr int kWavWaveFmtOffset = 8;
constexpr int kFlacMetadataBlockHeaderOffset = 4;
constexpr int kFlacMetadataBlockLengthOffset = 5;
constexpr int kFlacMetadataBlockLengthBytes = 3;
constexpr int kFlacMetadataBlockLength = 0x22;
#if defined(NDEBUG)
constexpr int kLeakIterations = 10;
constexpr int kLeakWarmupIterations = 3;
constexpr int kLeakWindowSize = 2;
constexpr double kMemoryExcerptSeconds = 10.0;
#else
constexpr int kLeakIterations = 5;
constexpr int kLeakWarmupIterations = 2;
constexpr int kLeakWindowSize = 2;
constexpr double kMemoryExcerptSeconds = 6.0;
#endif
constexpr double kMaxLeakGrowthMb = 220.0;
constexpr const char *kRamBudgetEnvVar = "WFCTTL_TEST_RAM_BUDGET_MB";
constexpr double kDefaultMaxRamBudgetMb = 500.0;
constexpr const char *kMalformedWavFlacTempName = "malformed_wav_flac";
constexpr int kLibraryStressGroups = 30;
constexpr int kLibraryStressCyclesPerGroup = 334;
constexpr int kLibraryStressCycleLength = 512;
constexpr double kLibraryScanBudgetMs = 1000.0;
constexpr std::array<char, 4> kWavRiffTag = {'R', 'I', 'F', 'F'};
constexpr std::array<char, 8> kWavWaveFmtTag = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
constexpr std::array<char, 4> kFlacTag = {'f', 'L', 'a', 'C'};

using wfcttl::tests::readPeakWorkingSetMb;
using wfcttl::tests::readWorkingSetMb;
using wfcttl::tests::uniqueTempRoot;

bool writeBytes(const std::filesystem::path &path, std::span<const uint8_t> bytes)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output.is_open())
    {
        return false;
    }
    output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return output.good();
}

bool isDecodeError(const core::ErrorCode code)
{
    return code == core::ErrorCode::UnsupportedFormat || code == core::ErrorCode::InvalidAudio;
}

double resolveRamBudgetMb()
{
    const auto *raw = std::getenv(kRamBudgetEnvVar);
    if (raw == nullptr || raw[0] == '\0')
    {
        return kDefaultMaxRamBudgetMb;
    }

    try
    {
        const auto parsed = std::stod(raw);
        if (parsed > 0.0)
        {
            return parsed;
        }
    }
    catch (...)
    {
    }
    return kDefaultMaxRamBudgetMb;
}

}

TEST_CASE("Stress and memory", "[stress][malformed][library][budget][memory][soak]")
{
    SECTION("Stress: malformed WAV, FLAC and MP3 files fail fast with explicit decode errors")
    {
        const auto tempRoot = uniqueTempRoot(kMalformedWavFlacTempName);
        const auto wavPath = tempRoot / "malformed.wav";
        const auto flacPath = tempRoot / "malformed.flac";
        const auto mp3Path = tempRoot / "malformed.mp3";

        std::array<uint8_t, kMalformedHeaderBytes> wavBytes{};
        std::copy_n(kWavRiffTag.begin(), kWavRiffTag.size(), reinterpret_cast<char *>(wavBytes.data() + kWavRiffOffset));
        std::copy_n(kWavWaveFmtTag.begin(), kWavWaveFmtTag.size(),
                    reinterpret_cast<char *>(wavBytes.data() + kWavWaveFmtOffset));
        REQUIRE(writeBytes(wavPath, wavBytes));

        std::array<uint8_t, kMalformedHeaderBytes> flacBytes{};
        std::copy_n(kFlacTag.begin(), kFlacTag.size(), reinterpret_cast<char *>(flacBytes.data()));
        flacBytes[kFlacMetadataBlockHeaderOffset] = 0x80U;
        for (int i = 0; i < kFlacMetadataBlockLengthBytes - 1; ++i)
        {
            flacBytes[kFlacMetadataBlockLengthOffset + i] = 0x00U;
        }
        flacBytes[kFlacMetadataBlockLengthOffset + kFlacMetadataBlockLengthBytes - 1] =
            static_cast<uint8_t>(kFlacMetadataBlockLength);
        REQUIRE(writeBytes(flacPath, flacBytes));
        REQUIRE(writeBytes(mp3Path, std::array<uint8_t, kMalformedHeaderBytes>{}));

        io::AudioFileLoader loader;
        const auto wavResult = loader.load(wavPath);
        const auto flacResult = loader.load(flacPath);
        const auto mp3Result = loader.load(mp3Path);
        REQUIRE_FALSE(wavResult);
        REQUIRE_FALSE(flacResult);
        REQUIRE_FALSE(mp3Result);

        const auto wavErrorOk = isDecodeError(wavResult.error().code);
        const auto flacErrorOk = isDecodeError(flacResult.error().code);
        REQUIRE(wavErrorOk);
        REQUIRE(flacErrorOk);
        const auto mp3ErrorOk = isDecodeError(mp3Result.error().code);
        REQUIRE(mp3ErrorOk);
    }

    SECTION("Stress: a library of 10 000 cycles in 30 groups scans within budget")
    {
        const auto root = uniqueTempRoot("library_scan_budget");
        for (int group = 0; group < kLibraryStressGroups; ++group)
        {
            char groupId[16];
            std::snprintf(groupId, sizeof(groupId), "%010d", group);
            library::CycleTable table;
            table.collectionName = groupId;
            for (int cycle = 1; cycle <= kLibraryStressCyclesPerGroup; ++cycle)
            {
                const auto start = static_cast<std::int64_t>(cycle) * kLibraryStressCycleLength;
                table.rows.push_back({cycle, start, start + kLibraryStressCycleLength, 1000.0f + static_cast<float>(cycle),
                                      110.0f, 0.25f, cycle % 10 == 0 ? "named" : "", {}, std::string("audio/source_") + groupId + ".wav",
                                      core::constants::kDefaultSampleRate});
            }
            const auto groupDir = root / groupId;
            REQUIRE(std::filesystem::create_directories(groupDir));
            REQUIRE(library::writeCycleTable(groupDir, table));
        }

        const auto startedAt = std::chrono::steady_clock::now();
        const auto index = pipeline::LibraryIndexer{}.refresh(root);
        const auto elapsedMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startedAt).count();
        REQUIRE(index);
        REQUIRE(index.value().entries.size() ==
                static_cast<size_t>(kLibraryStressGroups * kLibraryStressCyclesPerGroup));
        REQUIRE(index.value().warnings.empty());
        UNSCOPED_INFO("library scan of " << index.value().entries.size() << " cycles took " << elapsedMs << " ms");
        WARN("library scan of " << index.value().entries.size() << " cycles took " << elapsedMs << " ms");
        REQUIRE(elapsedMs < kLibraryScanBudgetMs);
    }

    SECTION("Memory: repeated real-audio pipeline runs stay within the RAM budget without leak-like growth")
    {
        const auto decoded = fixtures::loadScwsWav(io::DecodeWindow{0, kMemoryExcerptSeconds});
        REQUIRE(decoded);

        pipeline::PipelineOrchestrator orchestrator;
        const auto budgetMb = resolveRamBudgetMb();
        std::vector<double> memoryReadings;
        memoryReadings.reserve(static_cast<size_t>(kLeakIterations));
        for (int i = 0; i < kLeakIterations; ++i)
        {
            const auto root = uniqueTempRoot("leak_" + std::to_string(i));
            const auto result = orchestrator.run(
                {decoded.value(),
                 defaults::makePipelineConfig(root, "sess_mem_" + std::to_string(i), "exp_mem_" + std::to_string(i),
                                              fixtures::scwsWavPath().filename())});
            REQUIRE(result);
            REQUIRE(result.value().terminalState == pipeline::TerminalState::Completed);
            memoryReadings.push_back(readWorkingSetMb());
        }

        const auto head = std::accumulate(memoryReadings.begin() + kLeakWarmupIterations,
                                          memoryReadings.begin() + kLeakWarmupIterations + kLeakWindowSize, 0.0) /
                          static_cast<double>(kLeakWindowSize);
        const auto tail = std::accumulate(memoryReadings.end() - kLeakWindowSize, memoryReadings.end(), 0.0) /
                          static_cast<double>(kLeakWindowSize);
        REQUIRE((tail - head) <= kMaxLeakGrowthMb);
        const auto peakMb = readPeakWorkingSetMb();
        INFO("peak_working_set_mb: " << peakMb << ", ram_budget_mb: " << budgetMb << " (override with " << kRamBudgetEnvVar
                                     << ")");
        REQUIRE(peakMb <= budgetMb);
    }
}

