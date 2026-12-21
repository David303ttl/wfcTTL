// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>

#include "core/app_version.h"
#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "export/packager.h"
#include "export/packager_internal.h"
#include "pipeline/library_index.h"

namespace core = david303ttl::wfcTTL::core;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace pipeline = david303ttl::wfcTTL::pipeline;

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr double kTestWorkingRegionStartSeconds = 10.0;
constexpr double kTestWorkingRegionEndSeconds = 40.0;
constexpr int kTestWorkingRegionPresetSeconds = 60;
constexpr double kTestWorkingRegionViewportStartSeconds = 8.0;
constexpr double kTestWorkingRegionViewportEndSeconds = 42.0;

struct ParsedWav
{
    int sampleRate{0};
    int channels{0};
    int bitDepth{0};
    std::vector<int16_t> pcm;
};

[[nodiscard]] uint32_t readLe32(std::istream &stream)
{
    std::array<unsigned char, 4> bytes{};
    stream.read(reinterpret_cast<char *>(bytes.data()), 4);
    return static_cast<uint32_t>(bytes[0]) | (static_cast<uint32_t>(bytes[1]) << 8U) |
           (static_cast<uint32_t>(bytes[2]) << 16U) | (static_cast<uint32_t>(bytes[3]) << 24U);
}

[[nodiscard]] uint16_t readLe16(std::istream &stream)
{
    std::array<unsigned char, 2> bytes{};
    stream.read(reinterpret_cast<char *>(bytes.data()), 2);
    return static_cast<uint16_t>(bytes[0]) | (static_cast<uint16_t>(bytes[1]) << 8U);
}

[[nodiscard]] ParsedWav parseWav(const std::filesystem::path &path)
{
    std::ifstream stream(path, std::ios::binary);
    REQUIRE(stream.good());

    std::array<char, 4> chunk{};
    stream.read(chunk.data(), 4);
    REQUIRE(std::string(chunk.data(), chunk.size()) == "RIFF");
    (void)readLe32(stream);
    stream.read(chunk.data(), 4);
    REQUIRE(std::string(chunk.data(), chunk.size()) == "WAVE");

    ParsedWav parsed;
    bool hasFmt = false;
    bool hasData = false;
    while (stream.good() && (!hasFmt || !hasData))
    {
        stream.read(chunk.data(), 4);
        if (!stream.good())
        {
            break;
        }
        const auto chunkSize = readLe32(stream);
        const auto chunkId = std::string(chunk.data(), chunk.size());

        if (chunkId == "fmt ")
        {
            const auto audioFormat = readLe16(stream);
            parsed.channels = static_cast<int>(readLe16(stream));
            parsed.sampleRate = static_cast<int>(readLe32(stream));
            (void)readLe32(stream);
            (void)readLe16(stream);
            parsed.bitDepth = static_cast<int>(readLe16(stream));

            REQUIRE(audioFormat == 1);
            if (chunkSize > 16)
            {
                stream.seekg(static_cast<std::streamoff>(chunkSize - 16), std::ios::cur);
            }
            hasFmt = true;
            continue;
        }

        if (chunkId == "data")
        {
            parsed.pcm.resize(chunkSize / sizeof(int16_t));
            stream.read(reinterpret_cast<char *>(parsed.pcm.data()), static_cast<std::streamsize>(chunkSize));
            hasData = true;
            continue;
        }

        stream.seekg(static_cast<std::streamoff>(chunkSize), std::ios::cur);
    }

    REQUIRE(hasFmt);
    REQUIRE(hasData);
    return parsed;
}

[[nodiscard]] std::vector<float> makeCycle(const int length, const float phase, const float amplitude)
{
    std::vector<float> output(static_cast<size_t>(length), 0.0f);
    for (int i = 0; i < length; ++i)
    {
        const auto x = (kTwoPi * static_cast<float>(i) / static_cast<float>(length)) + phase;
        output[static_cast<size_t>(i)] = amplitude * std::sin(x) + 0.02f;
    }
    return output;
}

[[nodiscard]] std::vector<float> makeHighFrequencyCycle(const int length, const float normalizedFrequency)
{
    std::vector<float> output(static_cast<size_t>(length), 0.0f);
    for (int i = 0; i < length; ++i)
    {
        output[static_cast<size_t>(i)] = std::sin(kTwoPi * normalizedFrequency * static_cast<float>(i));
    }
    return output;
}

[[nodiscard]] std::vector<exporting::CycleInput> makeCycles(const int count)
{
    std::vector<exporting::CycleInput> cycles;
    cycles.reserve(static_cast<size_t>(count));

    for (int i = 0; i < count; ++i)
    {
        exporting::CycleInput cycle;
        cycle.cycleId = i + 1;
        cycle.sourceStartSample = i * 400;
        cycle.sourceEndSample = cycle.sourceStartSample + 367;
        cycle.sourceFile = "fixture.wav";
        cycle.samples = makeCycle(280 + (i % 5) * 37, static_cast<float>(i) * 0.13f, 0.5f + 0.01f * i);
        cycle.features.spectralCentroidHz = 100.0f + static_cast<float>(i);
        cycle.features.f0Hz = 65.4f + static_cast<float>(i);
        cycle.features.rms = 0.4f;
        cycle.features.spectralFlatness = 0.2f;
        cycle.features.oddEvenRatio = 1.0f;
        cycle.features.spectralRolloffHz = 4200.0f;
        cycle.features.spectralBandwidthHz = 900.0f;
        cycles.push_back(std::move(cycle));
    }

    return cycles;
}

[[nodiscard]] exporting::PackagingConfig baseConfig(const std::filesystem::path &root, const std::string &exportId)
{
    exporting::PackagingConfig config;
    config.outputRoot = root;
    config.exportId = exportId;
    config.targetCount = 4;
    config.chainMultiplier = 2;
    config.frameLength = core::constants::kDigitaktFrameLenC3;
    return config;
}

using wfcttl::tests::uniqueTempRoot;

[[nodiscard]] float highBandEnergyRatio(const std::vector<int16_t> &pcm)
{
    if (pcm.empty())
    {
        return 0.0f;
    }

    std::vector<float> samples(pcm.size(), 0.0f);
    for (size_t i = 0; i < pcm.size(); ++i)
    {
        samples[i] = static_cast<float>(pcm[i]) / 32768.0f;
    }

    const auto n = static_cast<int>(samples.size());
    const auto half = n / 2;
    double total = 0.0;
    double highBand = 0.0;
    for (int bin = 1; bin < half; ++bin)
    {
        double real = 0.0;
        double imag = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto phase = (kTwoPi * static_cast<float>(bin) * static_cast<float>(i)) / static_cast<float>(n);
            real += static_cast<double>(samples[static_cast<size_t>(i)]) * std::cos(phase);
            imag -= static_cast<double>(samples[static_cast<size_t>(i)]) * std::sin(phase);
        }

        const auto energy = (real * real) + (imag * imag);
        total += energy;
        if (bin >= static_cast<int>(0.40f * static_cast<float>(half)))
        {
            highBand += energy;
        }
    }

    return total > 0.0 ? static_cast<float>(highBand / total) : 0.0f;
}

[[nodiscard]] bool manifestListsCycle(const juce::var &manifest, const juce::String &libraryKey, const int64_t start,
                                      const int64_t end)
{
    const auto matches = [&](const juce::var &cycle) {
        return cycle["library_key"].toString() == libraryKey && static_cast<juce::int64>(cycle["source_start_sample"]) == start &&
               static_cast<juce::int64>(cycle["source_end_sample"]) == end;
    };
    for (const auto &chain : *manifest["chains"].getArray())
    {
        for (const auto &cycle : *chain["cycles"].getArray())
        {
            if (matches(cycle))
            {
                return true;
            }
        }
    }
    if (const auto *targets = manifest["target_length_cycles"].getArray())
    {
        for (const auto &target : *targets)
        {
            if (matches(target["cycle"]))
            {
                return true;
            }
        }
    }
    return false;
}

template <typename CycleContainer>
auto runPackager(exporting::Packager &packager, const CycleContainer &cycles,
                 const exporting::PackagingConfig &config)
{
    pipeline::CancellationToken cancelToken;
    return packager.run(cycles, config, cancelToken);
}

}

TEST_CASE("Packager rejects invalid requests and waits for the staging folder", "[export][commit]")
{
    SECTION("The output root lock covers preflight and package creation")
    {
        exporting::Packager packager;
        const auto root = uniqueTempRoot("output_root_lock");
        const auto lock = core::storage::ExclusiveFileLock::acquire(root / L".wfc_lock",
                                                                     core::ErrorCode::StorageCommitFailed);
        REQUIRE(lock);
        const auto blocked = runPackager(packager, makeCycles(8), baseConfig(root, "exp_locked"));
        REQUIRE_FALSE(blocked);
        REQUIRE(blocked.error().code == core::ErrorCode::StorageCommitFailed);
        REQUIRE_FALSE(std::filesystem::exists(root / L".wfc_staging"));
    }

    SECTION("Packager rejects invalid export requests without partial commits")
    {
        exporting::Packager packager;

        const auto underfillRoot = uniqueTempRoot("underfill");
        auto underfillConfig = baseConfig(underfillRoot, "exp_fixture_underfill");
        auto tooFew = makeCycles(3);

        const auto underfill = runPackager(packager, tooFew, underfillConfig);
        REQUIRE_FALSE(underfill);
        REQUIRE(underfill.error().code == core::ErrorCode::UnderfilledSelectionExportBlocked);
        REQUIRE_FALSE(std::filesystem::exists(underfillRoot / underfillConfig.exportId));

        const auto invalidRoot = uniqueTempRoot("invalid_id");
        auto invalidConfig = baseConfig(invalidRoot, "COM1");
        auto validCycles = makeCycles(8);

        const auto invalid = runPackager(packager, validCycles, invalidConfig);
        REQUIRE_FALSE(invalid);
        REQUIRE(invalid.error().code == core::ErrorCode::ExportWriteFailed);
        REQUIRE(std::filesystem::is_empty(invalidRoot));

        const auto unsupportedRoot = uniqueTempRoot("unsupported_length");
        auto unsupportedConfig = baseConfig(unsupportedRoot, "exp_unsupported_length");
        unsupportedConfig.frameLength = 400;

        const auto unsupported = runPackager(packager, validCycles, unsupportedConfig);
        REQUIRE_FALSE(unsupported);
        REQUIRE(unsupported.error().code == core::ErrorCode::InvalidArgument);
        REQUIRE_FALSE(std::filesystem::exists(unsupportedRoot / unsupportedConfig.exportId));
    }

    SECTION("Packager commit waits for another process to release the staging folder")
    {
        exporting::ExportPlan plan;
        const auto root = uniqueTempRoot("commit_retry");
        plan.stagingDir = root / ".wfc_staging" / "exp_commit";
        plan.exportDir = root / "exp_commit";
        REQUIRE(std::filesystem::create_directories(plan.stagingDir));
        const auto heldFile = plan.stagingDir / "held.wav";
        {
            std::ofstream(heldFile, std::ios::binary) << "data";
        }
        HANDLE held = ::CreateFileW(heldFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(held != INVALID_HANDLE_VALUE);

        SECTION("a handle released during the retries lets the commit succeed")
        {
            std::thread releaser([&held]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                ::CloseHandle(held);
            });
            const auto committed = exporting::commitPlan(plan);
            releaser.join();

            REQUIRE(committed);
            REQUIRE(std::filesystem::exists(plan.exportDir / "held.wav"));
            REQUIRE_FALSE(std::filesystem::exists(plan.stagingDir));
        }

        SECTION("a handle that stays open fails the commit and keeps the staging folder")
        {
            const auto committed = exporting::commitPlan(plan);
            ::CloseHandle(held);

            REQUIRE_FALSE(committed);
            REQUIRE(committed.error().code == core::ErrorCode::StorageCommitFailed);
            REQUIRE(std::filesystem::exists(plan.stagingDir / "held.wav"));
            REQUIRE_FALSE(std::filesystem::exists(plan.exportDir));
        }
    }
}

TEST_CASE("Packager output", "[export]")
{
    exporting::Packager packager;

    SECTION("WAV validation happens before output creation")
    {
        const auto root = uniqueTempRoot("invalid_wav_samples");
        const auto path = root / "invalid.wav";
        auto config = baseConfig(root, "exp_invalid_wav");
        const std::vector<float> invalidSamples{0.25f, std::numeric_limits<float>::infinity()};
        const auto written = exporting::writeWavFile(path, invalidSamples, config);
        REQUIRE_FALSE(written);
        REQUIRE_FALSE(std::filesystem::exists(path));
    }

    SECTION("Chain banks are deterministic 16-bit mono WAVs with exact dimensions at every rate and multiplier")
    {
        auto cycles = makeCycles(16);

        const auto c3Root = uniqueTempRoot("c3_det");
        auto c3Config = baseConfig(c3Root, "exp_fixture_c3");
        c3Config.frameLength = core::constants::kDigitaktFrameLenC3;

        const auto c3ResultA = runPackager(packager, cycles, c3Config);
        REQUIRE(c3ResultA);
        const auto c3ResultB = runPackager(packager, cycles, baseConfig(uniqueTempRoot("c3_det_b"), "exp_fixture_c3b"));
        REQUIRE(c3ResultB);

        REQUIRE(c3ResultA.value().chainFiles.size() == 2);
        REQUIRE(c3ResultA.value().packagingDiagnostics.requestedFrames == 8);
        REQUIRE(c3ResultA.value().packagingDiagnostics.preparedFrames == 8);
        REQUIRE(c3ResultA.value().packagingDiagnostics.chainFilesWritten == 2);
        REQUIRE(c3ResultA.value().packagingDiagnostics.estimatedBytesWritten > 0);
        const auto c3Wav = parseWav(c3ResultA.value().chainFiles.front());
        REQUIRE(c3Wav.sampleRate == 48000);
        REQUIRE(c3Wav.channels == 1);
        REQUIRE(c3Wav.bitDepth == 16);
        REQUIRE(c3Wav.pcm.size() == static_cast<size_t>(c3Config.targetCount * c3Config.frameLength));

        for (int frame = 0; frame < c3Config.targetCount; ++frame)
        {
            const auto base = static_cast<size_t>(frame * c3Config.frameLength);
            const auto end = base + static_cast<size_t>(c3Config.frameLength);
            int largestInnerStep = 0;
            for (size_t index = base + 1; index < end; ++index)
            {
                largestInnerStep = std::max(largestInnerStep, std::abs(c3Wav.pcm[index] - c3Wav.pcm[index - 1]));
            }
            REQUIRE(std::abs(c3Wav.pcm[base] - c3Wav.pcm[end - 1]) <= largestInnerStep + 2);
        }

        REQUIRE(c3Wav.pcm == parseWav(c3ResultB.value().chainFiles.front()).pcm);

        const auto c2Root = uniqueTempRoot("c2_det");
        auto c2Config = baseConfig(c2Root, "exp_fixture_c2");
        c2Config.frameLength = wfcttl::tests::kDigitaktFrameLenC2;

        const auto c2ResultA = runPackager(packager, cycles, c2Config);
        REQUIRE(c2ResultA);
        auto c2ConfigB = baseConfig(uniqueTempRoot("c2_det_b"), "exp_fixture_c2b");
        c2ConfigB.frameLength = wfcttl::tests::kDigitaktFrameLenC2;
        const auto c2ResultB = runPackager(packager, cycles, c2ConfigB);
        REQUIRE(c2ResultB);

        const auto c2Wav = parseWav(c2ResultA.value().chainFiles.front());
        REQUIRE(c2Wav.pcm.size() == static_cast<size_t>(c2Config.targetCount * c2Config.frameLength));

        REQUIRE(c2Wav.pcm == parseWav(c2ResultB.value().chainFiles.front()).pcm);
        REQUIRE(c3Wav.pcm != c2Wav.pcm);

        struct Case
        {
            int frameLength;
            int frameCount;
        };
        constexpr std::array<Case, 5> kCases{{{128, 4}, {367, 16}, {734, 64}, {2048, 16}, {367, 4}}};

        for (const auto &[frameLength, frameCount] : kCases)
        {
            INFO(frameLength << "/" << frameCount);
            const auto bankCycles = makeCycles(frameCount);
            auto bankConfig = baseConfig(uniqueTempRoot("bank_dimensions"), "exp_bank");
            bankConfig.frameLength = frameLength;
            bankConfig.targetCount = frameCount;
            bankConfig.chainMultiplier = 1;

            const auto bankResult = runPackager(packager, bankCycles, bankConfig);
            INFO((bankResult ? "" : bankResult.error().message));
            REQUIRE(bankResult);
            REQUIRE(bankResult.value().chainFiles.size() == 1);
            const auto bankWav = parseWav(bankResult.value().chainFiles.front());
            CHECK(bankWav.pcm.size() == static_cast<size_t>(frameCount * frameLength));

            CHECK(static_cast<int>(wfcttl::tests::readJsonFile(bankResult.value().exportJsonPath)["frame_length"]) == frameLength);
        }

        auto multiplierCycles = makeCycles(48);

        auto multiplierConfig = baseConfig(uniqueTempRoot("multiplier_non_power"), "exp_non_power");
        multiplierConfig.targetCount = 8;
        multiplierConfig.chainMultiplier = 6;

        const auto multiplierResult = runPackager(packager, multiplierCycles, multiplierConfig);
        REQUIRE(multiplierResult);
        REQUIRE(multiplierResult.value().chainFiles.size() == 6);
        REQUIRE(multiplierResult.value().packagingDiagnostics.requestedFrames == 48);
        REQUIRE(multiplierResult.value().packagingDiagnostics.preparedFrames == 48);
        REQUIRE(multiplierResult.value().packagingDiagnostics.chainFilesWritten == 6);

        auto rateConfig = baseConfig(uniqueTempRoot("rate_44k1"), "exp_fixture_44k1");
        rateConfig.sampleRate = core::constants::kExportSampleRate44k1;

        REQUIRE_FALSE(runPackager(packager, makeCycles(16), rateConfig));

        rateConfig.frameLength = core::constants::kFrameLenC3At44k1;
        const auto rateResult = runPackager(packager, makeCycles(16), rateConfig);
        REQUIRE(rateResult);
        CHECK(rateResult.value().chainFiles.front().filename().string().starts_with("c3_"));
        const auto rateWav = parseWav(rateResult.value().chainFiles.front());
        CHECK(rateWav.sampleRate == core::constants::kExportSampleRate44k1);
        CHECK(rateWav.pcm.size() == static_cast<size_t>(rateConfig.targetCount * rateConfig.frameLength));
    }

    SECTION("The high-quality resampler and dither modes shape the written samples and are recorded")
    {
        std::vector<exporting::CycleInput> highFrequencyCycles;
        highFrequencyCycles.reserve(8);
        for (int i = 0; i < 8; ++i)
        {
            exporting::CycleInput cycle;
            cycle.cycleId = i + 1;
            cycle.sourceStartSample = i * 64;
            cycle.sourceEndSample = cycle.sourceStartSample + 31;
            cycle.samples = makeHighFrequencyCycle(31 + (i % 3), 0.45f);
            highFrequencyCycles.push_back(std::move(cycle));
        }

        auto hqConfig = baseConfig(uniqueTempRoot("hq_resampler"), "exp_hq");
        hqConfig.chainMultiplier = 1;
        const auto hq = runPackager(packager, highFrequencyCycles, hqConfig);
        REQUIRE(hq);

        auto linearConfig = baseConfig(uniqueTempRoot("linear_resampler"), "exp_linear");
        linearConfig.chainMultiplier = 1;
        linearConfig.resamplerPolicy = exporting::ResamplerPolicy::LinearFallback;
        const auto linear = runPackager(packager, highFrequencyCycles, linearConfig);
        REQUIRE(linear);

        const auto hqWav = parseWav(hq.value().chainFiles.front());
        const auto linearWav = parseWav(linear.value().chainFiles.front());
        REQUIRE_FALSE(hqWav.pcm.empty());
        REQUIRE_FALSE(linearWav.pcm.empty());

        const auto hqHighBandRatio = highBandEnergyRatio(hqWav.pcm);
        const auto linearHighBandRatio = highBandEnergyRatio(linearWav.pcm);
        REQUIRE(hqHighBandRatio <= linearHighBandRatio + 0.02f);

        std::vector<exporting::CycleInput> edgeLengthCycles;
        edgeLengthCycles.reserve(8);
        for (int i = 0; i < 8; ++i)
        {
            exporting::CycleInput cycle;
            cycle.cycleId = i + 1;
            cycle.sourceStartSample = i * 8;
            cycle.sourceEndSample = cycle.sourceStartSample + 2;
            cycle.samples = std::vector<float>{-0.25f, 0.25f + (0.01f * static_cast<float>(i))};
            edgeLengthCycles.push_back(std::move(cycle));
        }
        auto edgeConfig = baseConfig(uniqueTempRoot("edge_resampler"), "exp_edge");
        edgeConfig.chainMultiplier = 1;
        const auto edge = runPackager(packager, edgeLengthCycles, edgeConfig);
        REQUIRE(edge);
        const auto edgeWav = parseWav(edge.value().chainFiles.front());
        REQUIRE_FALSE(edgeWav.pcm.empty());

        const auto edgeRepeat = runPackager(packager, edgeLengthCycles,
                                             baseConfig(uniqueTempRoot("edge_resampler_repeat"), "exp_edge_b"));
        REQUIRE(edgeRepeat);
        REQUIRE(edgeWav.pcm == parseWav(edgeRepeat.value().chainFiles.front()).pcm);

        auto cycles = makeCycles(8);

        auto tpdfConfig = baseConfig(uniqueTempRoot("dither_tpdf"), "exp_dither_tpdf");
        tpdfConfig.chainMultiplier = 1;
        tpdfConfig.ditherMode = exporting::DitherMode::Tpdf;
        const auto tpdf = runPackager(packager, cycles, tpdfConfig);
        REQUIRE(tpdf);

        auto noneConfig = baseConfig(uniqueTempRoot("dither_none"), "exp_dither_none");
        noneConfig.chainMultiplier = 1;
        noneConfig.ditherMode = exporting::DitherMode::None;
        const auto none = runPackager(packager, cycles, noneConfig);
        REQUIRE(none);

        REQUIRE(parseWav(tpdf.value().chainFiles.front()).pcm != parseWav(none.value().chainFiles.front()).pcm);

        REQUIRE(wfcttl::tests::readJsonFile(tpdf.value().exportJsonPath)["dither_mode"].toString() == "tpdf");
        REQUIRE(wfcttl::tests::readJsonFile(none.value().exportJsonPath)["dither_mode"].toString() == "none");
    }

    SECTION("Export folders hold named chains, normalized target-length cycles and a provenance manifest")
    {
        auto namingCycles = makeCycles(16);
        const auto namingRoot = uniqueTempRoot("naming_collision");

        auto namingConfig = baseConfig(namingRoot, "exp_fixture_names");
        const auto first = runPackager(packager, namingCycles, namingConfig);
        REQUIRE(first);
        REQUIRE(first.value().resolvedExportId == "exp_fixture_names");
        REQUIRE(first.value().chainFiles[0].filename().string() == "c3_4_001.wav");
        REQUIRE(first.value().chainFiles[1].filename().string() == "c3_4_002.wav");

        REQUIRE(first.value().chainCycleIds.size() == 2);
        REQUIRE(first.value().chainCycleIds[0] == std::vector<int>({1, 2, 3, 4}));
        REQUIRE(first.value().chainCycleIds[1] == std::vector<int>({5, 6, 7, 8}));

        const auto second = runPackager(packager, namingCycles, namingConfig);
        REQUIRE(second);
        REQUIRE(second.value().resolvedExportId == "exp_fixture_names_c01");
        REQUIRE(std::filesystem::exists(second.value().exportDir));
        REQUIRE(second.value().packagingDiagnostics.exportIdCollisionResolved);
        REQUIRE_FALSE(second.value().diagnostics.empty());

        namingConfig.exportId = "custom_names";
        namingConfig.chainMultiplier = 1;
        namingConfig.writeTargetLengthCycles = true;
        namingCycles[1].cycleId = namingCycles[0].cycleId;
        namingCycles[1].libraryKey = "0123456789/1";
        namingCycles[3] = namingCycles[0];
        namingConfig.cycleFilenameTemplate = "{export}_{group}{id}";
        const auto custom = runPackager(packager, namingCycles, namingConfig);
        REQUIRE(custom);
        REQUIRE(custom.value().targetLengthCycleFiles.size() == 3);
        CHECK(custom.value().targetLengthCycleFiles[0].filename().string() == "custom_names_000001.wav");
        CHECK(custom.value().targetLengthCycleFiles[1].filename().string() == "custom_names_0123456789_000001.wav");
        CHECK(wfcttl::tests::readTextFile(custom.value().exportJsonPath).find("custom_names_0123456789_000001.wav") != std::string::npos);
        for (const auto &invalid : {"same", "../{id}", "{unknown}", "CON"})
        {
            namingConfig.exportId = "invalid_names";
            namingConfig.cycleFilenameTemplate = invalid;
            const auto failed = runPackager(packager, namingCycles, namingConfig);
            REQUIRE_FALSE(failed);
            CHECK(failed.error().code == core::ErrorCode::InvalidArgument);
            CHECK_FALSE(std::filesystem::exists(namingRoot / "invalid_names"));
        }

        auto normalizationCycles = makeCycles(4);
        normalizationCycles[3] = normalizationCycles[0];
        const auto normalizationRoot = uniqueTempRoot("cycle_normalization");
        auto normalizationConfig = baseConfig(normalizationRoot, "exp_fixture_cycles");
        normalizationConfig.chainMultiplier = 1;
        normalizationConfig.writeTargetLengthCycles = true;
        normalizationConfig.ditherMode = exporting::DitherMode::None;

        const auto normalizationResult = runPackager(packager, normalizationCycles, normalizationConfig);
        REQUIRE(normalizationResult);
        REQUIRE(normalizationResult.value().targetLengthCycleFiles.size() == 3U);
        REQUIRE(normalizationResult.value().packagingDiagnostics.targetLengthCyclesWritten == 3U);
        REQUIRE(normalizationResult.value().targetLengthCycleFiles.front() ==
                normalizationResult.value().exportDir / "cycles" / "len367" / "cycle_000001.wav");

        const auto targetPeak =
            std::pow(10.0, static_cast<double>(core::constants::kNormalizationPeakTargetDbfs) / 20.0) * 32767.0;
        const auto chain = parseWav(normalizationResult.value().chainFiles.front());
        for (size_t index = 0; index < normalizationResult.value().targetLengthCycleFiles.size(); ++index)
        {
            const auto normalizationWav = parseWav(normalizationResult.value().targetLengthCycleFiles[index]);
            REQUIRE(normalizationWav.pcm.size() == static_cast<size_t>(normalizationConfig.frameLength));
            const auto frameStart = chain.pcm.begin() + static_cast<std::ptrdiff_t>(index * normalizationConfig.frameLength);
            REQUIRE(std::equal(normalizationWav.pcm.begin(), normalizationWav.pcm.end(), frameStart));

            int peak = 0;
            for (const auto sample : normalizationWav.pcm)
            {
                peak = std::max(peak, std::abs(static_cast<int>(sample)));
            }
            REQUIRE(static_cast<double>(peak) == Approx(targetPeak).margin(2.0));
        }

        normalizationConfig.exportId = "exp_fixture_no_cycles";
        normalizationConfig.writeTargetLengthCycles = false;
        const auto chainsOnly = runPackager(packager, normalizationCycles, normalizationConfig);
        REQUIRE(chainsOnly);
        REQUIRE(chainsOnly.value().targetLengthCycleFiles.empty());
        REQUIRE_FALSE(std::filesystem::exists(chainsOnly.value().exportDir / "cycles"));

        auto metadataCycles = makeCycles(8);
        metadataCycles[1].cycleId = 1;
        metadataCycles[1].libraryKey = "0123456789/1";
        metadataCycles[2].cycleId = 1;
        metadataCycles[2].libraryKey = "abcdef0123/1";

        const auto metadataRoot = uniqueTempRoot("metadata");
        auto metadataConfig = baseConfig(metadataRoot, "exp_fixture_meta");
        metadataConfig.chainMultiplier = 1;
        metadataConfig.writeTargetLengthCycles = true;
        metadataConfig.workingRegion = david303ttl::wfcTTL::ui::WorkingRegionSnapshot{
            kTestWorkingRegionStartSeconds,
            kTestWorkingRegionEndSeconds,
            true,
            false,
            kTestWorkingRegionPresetSeconds,
            kTestWorkingRegionViewportStartSeconds,
            kTestWorkingRegionViewportEndSeconds};

        const auto metadataResult = runPackager(packager, metadataCycles, metadataConfig);
        REQUIRE(metadataResult);
        REQUIRE(metadataResult.value().exportDir == metadataRoot / "exp_fixture_meta");
        REQUIRE(std::filesystem::exists(metadataResult.value().exportJsonPath));
        for (const auto &entry : std::filesystem::directory_iterator(metadataRoot))
        {
            REQUIRE(entry.path().filename() == "exp_fixture_meta");
        }
        for (const auto &entry : std::filesystem::directory_iterator(metadataResult.value().exportDir))
        {
            const auto name = entry.path().filename();
            REQUIRE((name == "chains" || name == "cycles" || name == "export.json"));
        }
        std::vector<std::string> targetNames;
        for (const auto &path : metadataResult.value().targetLengthCycleFiles)
        {
            targetNames.push_back(path.filename().string());
        }
        REQUIRE(targetNames == std::vector<std::string>{"cycle_000001.wav", "cycle_0123456789_000001.wav",
                                                        "cycle_abcdef0123_000001.wav", "cycle_000004.wav"});

        const auto manifest = wfcttl::tests::readJsonFile(metadataResult.value().exportJsonPath);
        REQUIRE(manifest["schema_version"].toString() == core::kAppVersion);
        REQUIRE(manifest["export_id"].toString() == "exp_fixture_meta");
        REQUIRE(manifest["chains"][0]["file"].toString() == "chains/c3_4_001.wav");
        REQUIRE(manifest["target_length_cycles"][1]["file"].toString() == "cycles/len367/cycle_0123456789_000001.wav");
        REQUIRE(manifestListsCycle(manifest, "0123456789/1", 400, 767));
        REQUIRE(manifestListsCycle(manifest, "", 0, 367));
        REQUIRE(manifest["working_region"].hasProperty("region_start_seconds"));
        REQUIRE(static_cast<double>(manifest["normalization"]["peak_target_dbfs"]) ==
                Approx(core::constants::kNormalizationPeakTargetDbfs));
        REQUIRE_FALSE(static_cast<bool>(manifest["normalization"]["allow_clipping"]));
    }
}
