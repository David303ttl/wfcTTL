// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "detection_test_utils.h"
#include "test_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "core/constants.h"
#include "core/error.h"
#include "detection/detection_method_adapters.h"
#include "detection/detector.h"
#include "detection/detector_internal.h"
#include "export/packager.h"
#include "io/audio_file_loader.h"
#include "pipeline/command_utils.h"
#include "pipeline/orchestrator.h"
#include "pipeline/stage_constants.h"
#include "real_audio_fixtures.h"
#include "real_audio_test_defaults.h"
#include "selection/selector.h"

namespace core = david303ttl::wfcTTL::core;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace io = david303ttl::wfcTTL::io;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace fixtures = david303ttl::wfcTTL::tests::fixtures;
namespace defaults = david303ttl::wfcTTL::tests::defaults;
namespace detection = david303ttl::wfcTTL::detection;
namespace selection = david303ttl::wfcTTL::selection;

namespace {

constexpr char kRerunSessionId[] = "sess_rerun";
constexpr char kRerunExportId[] = "exp_rerun";

constexpr int kScwsParamMinCycleLength = 240;
constexpr int kScwsParamMaxCycleLength = 960;
constexpr int kScwsParamMaxCyclesModeC = 2000;

constexpr float kScwsSelectionTolerance = 0.25f;
constexpr float kScwsSelectionMinCycleRms = 0.0f;
constexpr size_t kScwsSelectionMinCandidates = 12U;
constexpr int kScwsSelectionTargetCount = 4;
constexpr int kScwsSelectionAltSeed = 1337;
constexpr float kScwsSelectionStrictLimit = 0.5f;
constexpr int kScwsSelectionCoarseBins = 2;
constexpr float kScwsSelectionMinConfidence = 0.0f;

constexpr char kAssistedScenarioSessionId[] = "sess_assisted_scws";
constexpr char kExportJsonFrameLengthKey[] = "\"frame_length\": ";
constexpr char kExportJsonFrameCountKey[] = "\"frame_count\": ";
constexpr char kExportJsonChainMultiplierKey[] = "\"chain_multiplier\": ";

using wfcttl::tests::readTextFile;
using wfcttl::tests::uniqueTempRoot;

void requireCyclesWithinBounds(const std::vector<detection::Cycle> &cycles, const int minCycleLength,
                               const int maxCycleLength)
{
    for (const auto &cycle : cycles)
    {
        REQUIRE(cycle.lengthSamples >= minCycleLength);
        REQUIRE(cycle.lengthSamples <= maxCycleLength);
    }
}

[[nodiscard]] std::vector<std::string> expectedStageSequence()
{
    return {pipeline::kStageAnalyze, pipeline::kStageSelect, pipeline::kStageExport};
}

[[nodiscard]] core::AudioBuffer loadAndVerifyExportedWav(const io::AudioFileLoader &loader,
                                                       const std::filesystem::path &wavPath)
{
    REQUIRE(std::filesystem::exists(wavPath));
    const auto loaded = loader.load(wavPath, io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
    REQUIRE(loaded);
    REQUIRE(loaded.value().sampleRate() == core::constants::kDefaultSampleRate);
    REQUIRE(loaded.value().numChannels() == core::constants::kExportChannels);
    return loaded.value();
}

void verifyAssistedPipelineRun(const core::AudioBuffer &input, const pipeline::PipelineConfig &config,
                               const std::filesystem::path &outputRoot)
{
    pipeline::PipelineOrchestrator orchestrator;
    const auto result = orchestrator.run({input, config});
    REQUIRE(result);

    const auto &report = result.value();
    REQUIRE(report.terminalState == pipeline::TerminalState::Completed);
    REQUIRE(report.workerThreadId != std::this_thread::get_id());
    REQUIRE(report.determinismVerified);
    REQUIRE(report.stageSequence == expectedStageSequence());
    REQUIRE(report.stageTimings.size() == defaults::kExpectedStageCount);
    REQUIRE(report.detectionResult.cycles.size() >= defaults::kScwsFirst30sMinCycles);
    requireCyclesWithinBounds(report.detectionResult.cycles, config.detectionConfig.minCycleLength,
                            config.detectionConfig.maxCycleLength);
    for (const auto &cycle : report.detectionResult.cycles)
    {
        REQUIRE(cycle.startSample >= 0);
        REQUIRE(cycle.endSample <= input.numFrames());
    }

    const auto expectedSelectedCount =
        static_cast<size_t>(config.selectionConfig.targetCount * config.selectionConfig.chainMultiplier);
    REQUIRE(report.selectionResult.selectedIndices.size() == expectedSelectedCount);
    REQUIRE_FALSE(report.selectionResult.underfilledExportBlocked);

    std::unordered_set<int> uniqueSelectedIndices(report.selectionResult.selectedIndices.begin(),
                                                  report.selectionResult.selectedIndices.end());
    REQUIRE(uniqueSelectedIndices.size() == expectedSelectedCount);

    REQUIRE(report.packageResult.chainCycleIds.size() ==
            static_cast<size_t>(config.packagingConfig.chainMultiplier));
    std::unordered_set<int> uniqueExportedCycleIds;
    for (const auto &chainIds : report.packageResult.chainCycleIds)
    {
        REQUIRE(chainIds.size() == static_cast<size_t>(config.packagingConfig.targetCount));
        uniqueExportedCycleIds.insert(chainIds.begin(), chainIds.end());
    }
    REQUIRE(uniqueExportedCycleIds.size() == expectedSelectedCount);

    const io::AudioFileLoader loader;
    const auto expectedTargetCycles = config.packagingConfig.writeTargetLengthCycles ? expectedSelectedCount : 0U;
    REQUIRE(report.packageResult.targetLengthCycleFiles.size() == expectedTargetCycles);
    for (const auto &cycleWavPath : report.packageResult.targetLengthCycleFiles)
    {
        const auto loadedCycle = loadAndVerifyExportedWav(loader, cycleWavPath);
        REQUIRE(loadedCycle.numFrames() == config.packagingConfig.frameLength);
    }

    REQUIRE(report.packageResult.chainFiles.size() ==
            static_cast<size_t>(config.packagingConfig.chainMultiplier));
    const int expectedChainFrames = config.packagingConfig.targetCount * config.packagingConfig.frameLength;
    for (const auto &chainWavPath : report.packageResult.chainFiles)
    {
        const auto loadedChain = loadAndVerifyExportedWav(loader, chainWavPath);
        REQUIRE(loadedChain.numFrames() == expectedChainFrames);
    }

    REQUIRE(std::filesystem::exists(report.packageResult.exportJsonPath));
    REQUIRE(report.packageResult.exportDir == outputRoot / config.packagingConfig.exportId);
    for (const auto &entry : std::filesystem::directory_iterator(outputRoot))
    {
        const auto name = entry.path().filename();
        REQUIRE(name == config.packagingConfig.exportId);
    }

    const auto exportJson = readTextFile(report.packageResult.exportJsonPath);
    REQUIRE(exportJson.find(std::string(kExportJsonFrameLengthKey) +
                            std::to_string(config.packagingConfig.frameLength)) != std::string::npos);
    REQUIRE(exportJson.find(std::string(kExportJsonFrameCountKey) +
                            std::to_string(config.packagingConfig.targetCount)) != std::string::npos);
    REQUIRE(exportJson.find(std::string(kExportJsonChainMultiplierKey) +
                            std::to_string(config.packagingConfig.chainMultiplier)) != std::string::npos);
}

[[nodiscard]] pipeline::PipelineReport runWithProgress(const core::AudioBuffer &input, const char *rootName)
{
    const auto root = uniqueTempRoot(rootName);
    auto config = defaults::makeAppDefaultPipelineConfig(root, kRerunSessionId, kRerunExportId,
                                                         fixtures::scwsWavPath().filename());
    config.packagingConfig.writeTargetLengthCycles = true;
    std::vector<pipeline::PipelineProgress> events;
    pipeline::PipelineOrchestrator orchestrator;
    const auto result = orchestrator.run(
        {input, config}, [&events](const pipeline::PipelineProgress &progress) { events.push_back(progress); });
    REQUIRE(result);

    const auto &report = result.value();
    REQUIRE(report.terminalState == pipeline::TerminalState::Completed);
    REQUIRE(report.determinismVerified);
    REQUIRE(report.workerThreadId != std::this_thread::get_id());
    REQUIRE(report.stageSequence == expectedStageSequence());
    REQUIRE(report.stageTimings.size() == defaults::kExpectedStageCount);
    REQUIRE(report.selectionResult.selectedIndices.size() ==
            static_cast<size_t>(config.selectionConfig.targetCount));
    REQUIRE_FALSE(report.packageResult.targetLengthCycleFiles.empty());
    REQUIRE_FALSE(report.packageResult.chainFiles.empty());
    REQUIRE(std::filesystem::exists(report.packageResult.exportJsonPath));

    float lastProgress = 0.0f;
    for (const auto &event : events)
    {
        REQUIRE(event.normalizedProgress >= lastProgress);
        lastProgress = event.normalizedProgress;
        REQUIRE(event.sessionId == kRerunSessionId);
        REQUIRE(event.exportId == kRerunExportId);
        REQUIRE_FALSE(event.runId.empty());
    }
    REQUIRE(lastProgress == Approx(defaults::kExpectedCompletedProgress));
    return report;
}

[[nodiscard]] std::string readBytes(const std::filesystem::path &path)
{
    std::ifstream stream(path, std::ios::binary);
    REQUIRE(stream.good());
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void requireIdenticalFiles(const std::vector<std::filesystem::path> &first,
                           const std::vector<std::filesystem::path> &second)
{
    REQUIRE(first.size() == second.size());
    for (size_t index = 0; index < first.size(); ++index)
    {
        INFO("file: " << first[index].filename().string());
        REQUIRE(first[index].filename() == second[index].filename());
        const auto identical = readBytes(first[index]) == readBytes(second[index]);
        REQUIRE(identical);
    }
}

}

TEST_CASE("SCWS real-audio detection, selection and pipeline", "[integration][real-audio][wav][detection][diagnostics][selection][parameters][scenario][rerun]")
{
    SECTION("SCWS WAV default detection is valid, deterministic and rebuilds from its own spans")
    {
        const auto decoded = fixtures::loadScwsWav(fixtures::first30Seconds());
        REQUIRE(decoded);

        detection::Detector detector;
        const auto detectionConfig = defaults::makeAppDefaultDetectionConfig();
        detection::ValidationDiagnostics diagnostics;
        const auto detectionResult =
            detector.run(decoded.value(), detection::Mode::Analysis, detectionConfig, &diagnostics);

        INFO("validation diagnostics: " << detection::formatValidationDiagnostics(diagnostics));
        const auto rejectedTotal = diagnostics.rejectedOutOfRangeCount + diagnostics.rejectedLowRmsCount +
                                   diagnostics.rejectedBoundaryOffsetCount + diagnostics.rejectedSpectralErrorCount;
        REQUIRE(diagnostics.potentialCycleCount == diagnostics.acceptedCycleCount + rejectedTotal);
        REQUIRE(diagnostics.refinedBoundaryCount >= diagnostics.acceptedCycleCount);
        REQUIRE(detectionResult);
        REQUIRE(diagnostics.acceptedCycleCount == static_cast<int>(detectionResult.value().cycles.size()));
        REQUIRE(detectionResult.value().cycles.size() >= defaults::kScwsFirst30sMinCycles);
        requireCyclesWithinBounds(detectionResult.value().cycles, detectionConfig.minCycleLength,
                                  detectionConfig.maxCycleLength);

        const auto determinismWindow = fixtures::loadScwsWav(io::DecodeWindow{0, 5.0});
        REQUIRE(determinismWindow);
        wfcttl::tests::requireDetectorDeterminismAndParallelEquivalence(
            detector, determinismWindow.value(), detection::Mode::Analysis, detectionConfig);

        REQUIRE(detectionResult.value().cycles.size() > 10U);
        const auto &cycles = detectionResult.value().cycles;
        std::vector<detection::CycleSpan> spans{{cycles[4].startSample, cycles[4].endSample},
                                                {cycles[6].startSample, cycles[6].endSample},
                                                {cycles[7].startSample, cycles[7].endSample}};
        spans[2].startSample = spans[1].endSample - 2;
        const auto rebuilt = detector.rebuildFromSpans(decoded.value(), detection::Mode::Analysis, detectionConfig, spans);
        REQUIRE(rebuilt);
        REQUIRE(rebuilt.value().cycles.size() == spans.size());
        REQUIRE(rebuilt.value().cycles[0].endSample < rebuilt.value().cycles[1].startSample);
        REQUIRE(rebuilt.value().cycles[2].startSample < rebuilt.value().cycles[1].endSample);
    }

    SECTION("SCWS WAV exercises selection parameter matrix")
    {
        const auto decoded = fixtures::loadScwsWav(fixtures::first30Seconds());
        REQUIRE(decoded);

        detection::Detector detector;
        detection::Config dcfg = defaults::makeAppDefaultDetectionConfig();
        dcfg.minCycleLength = kScwsParamMinCycleLength;
        dcfg.maxCycleLength = kScwsParamMaxCycleLength;
        dcfg.cycleLengthTolerance = kScwsSelectionTolerance;
        dcfg.minCycleRms = kScwsSelectionMinCycleRms;
        dcfg.maxCyclesModeC = kScwsParamMaxCyclesModeC;
        const auto detectionResult = detector.run(decoded.value(), detection::Mode::Analysis, dcfg);
        REQUIRE(detectionResult);
        const auto mono = decoded.value().getMono();
        REQUIRE(mono);
        const auto candidates = pipeline::makeSelectionCandidates(detectionResult.value(), mono.value());
        REQUIRE(candidates);
        REQUIRE(candidates.value().size() >= kScwsSelectionMinCandidates);

        selection::Selector selector;
        std::vector<selection::Config> configs;

        auto s0 = defaults::makeSelectionConfig(defaults::kDeterministicSeed, kScwsSelectionTargetCount);
        s0.strategy = selection::Strategy::ThresholdUnique;
        s0.balanceBy = selection::BalanceAxis::SpectralCentroid;
        configs.push_back(s0);

        auto s1 = s0;
        s1.strategy = selection::Strategy::MaxMin;
        s1.balanceBy = selection::BalanceAxis::Hybrid;
        s1.seed = kScwsSelectionAltSeed;
        configs.push_back(s1);

        auto s2 = s0;
        s2.numBins = kScwsSelectionCoarseBins;
        s2.similarityLimit = kScwsSelectionStrictLimit;
        s2.prefilterRules.minConfidence = kScwsSelectionMinConfidence;
        configs.push_back(s2);

        for (const auto &cfg : configs)
        {
            const auto result = selector.run(candidates.value(), cfg);
            REQUIRE(result);
            const auto count = static_cast<int>(result.value().selectedIndices.size());
            REQUIRE(count > 0);
            REQUIRE(count <= cfg.targetCount);
            REQUIRE(result.value().underfilledExportBlocked == (count < cfg.targetCount));
            if (cfg.strategy == selection::Strategy::ThresholdUnique)
            {
                CHECK(result.value().closestPairSimilarity < cfg.similarityLimit);
            }
            else
            {
                CHECK(count == cfg.targetCount);
            }
        }
    }

    SECTION("Assisted scenario runs headless through PipelineOrchestrator on a SCWS WAV working region")
    {
        constexpr int kRegionStartSeconds = 15;
        constexpr int kRegionDurationSeconds = 30;
        constexpr int kSampleRate = core::constants::kDefaultSampleRate;
        const auto region = fixtures::loadScwsWav(
            io::DecodeWindow{kRegionStartSeconds * kSampleRate, kRegionDurationSeconds});
        REQUIRE(region);
        REQUIRE(region.value().numFrames() == kRegionDurationSeconds * kSampleRate);

        const auto root = uniqueTempRoot("scws_assisted_region");
        const auto config = defaults::makeAppDefaultPipelineConfig(
            root, kAssistedScenarioSessionId, "exp_assisted_region", fixtures::scwsWavPath().filename());
        verifyAssistedPipelineRun(region.value(), config, root);
    }

    SECTION("Repeated runs export identical files and report ordered progress")
    {
        const auto decoded = fixtures::loadScwsWav(fixtures::first30Seconds());
        REQUIRE(decoded);

        const auto first = runWithProgress(decoded.value(), "first_run");
        const auto second = runWithProgress(decoded.value(), "second_run");
        REQUIRE(first.selectionResult.selectedIndices == second.selectionResult.selectedIndices);
        requireIdenticalFiles(first.packageResult.targetLengthCycleFiles, second.packageResult.targetLengthCycleFiles);
        requireIdenticalFiles(first.packageResult.chainFiles, second.packageResult.chainFiles);
    }
}
