// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_TESTS_REAL_AUDIO_TEST_DEFAULTS_H
#define DAVID303TTL_WFCTTL_TESTS_REAL_AUDIO_TEST_DEFAULTS_H

#include <cstdint>
#include <filesystem>
#include <string>

#include "core/constants.h"
#include "detection/detector.h"
#include "pipeline/orchestrator.h"
#include "selection/selector.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::tests::defaults {

constexpr uint64_t kDeterministicSeed = 20260313ULL;
constexpr int kTargetCount = 8;
constexpr int kSelectionNumBins = 4;
constexpr int kChainMultiplier = 1;

constexpr int kDetectionMinCycleLength = 128;
constexpr int kDetectionMaxCycleLength = 2048;
constexpr int kDetectionMaxCyclesModeC = 512;

constexpr size_t kScwsFirst30sMinCycles = 100U;
constexpr size_t kScwsFullFileMinCycles = 1000U;
constexpr double kScws120sExcerptDurationSeconds = 120.0;

constexpr int kExpectedStageCount = 3;
constexpr float kExpectedCompletedProgress = 1.0f;

inline selection::Config makeSelectionConfig(const uint64_t runSeed, const int targetCount = kTargetCount)
{
    selection::Config config;
    config.strategy = selection::Strategy::MaxMin;
    config.targetCount = targetCount;
    config.numBins = kSelectionNumBins;
    config.balanceBy = selection::BalanceAxis::SpectralCentroid;
    config.chainMultiplier = kChainMultiplier;
    config.seed = static_cast<int>(runSeed & 0x7fffffffU);
    return config;
}

inline detection::Config makeDetectionConfig()
{
    detection::Config config;
    config.minCycleLength = kDetectionMinCycleLength;
    config.maxCycleLength = kDetectionMaxCycleLength;
    config.maxCyclesModeC = kDetectionMaxCyclesModeC;
    return config;
}

inline detection::Config makeAppDefaultDetectionConfig() noexcept
{
    return detection::Config{};
}

inline pipeline::PipelineConfig makePipelineConfig(const std::filesystem::path &root, const std::string &sessionId,
                                                   const std::string &exportId, const std::filesystem::path &sourceFile,
                                                   const uint64_t runSeed = kDeterministicSeed,
                                                   const int targetCount = kTargetCount)
{
    pipeline::PipelineConfig config;
    config.detectionMode = detection::Mode::AllScw;
    config.detectionConfig = makeDetectionConfig();
    config.selectionConfig = makeSelectionConfig(runSeed, targetCount);
    config.packagingConfig.outputRoot = root;
    config.packagingConfig.exportId = exportId;
    config.sessionId = sessionId;
    config.sourceFile = sourceFile;
    config.packagingConfig.targetCount = targetCount;
    config.packagingConfig.chainMultiplier = kChainMultiplier;
    config.packagingConfig.frameLength = core::constants::kDigitaktFrameLenC3;
    config.packagingConfig.writeTargetLengthCycles = true;
    config.runSeed = runSeed;
    config.deterministicMode = true;
    return config;
}

inline pipeline::PipelineConfig makeAppDefaultPipelineConfig(
    const std::filesystem::path &root, const std::string &sessionId, const std::string &exportId,
    const std::filesystem::path &sourceFile, const uint64_t runSeed = kDeterministicSeed,
    const int chainMultiplier = core::constants::kDefaultChainMultiplier)
{
    const auto detectionSettings = ui::DetectionSettings::defaults();
    const auto selectionSettings = ui::SelectionSettings::defaults();
    const auto exportSettings = ui::ExportSettings::defaults();

    pipeline::PipelineConfig config;
    config.detectionMode = detectionSettings.mode;
    config.detectionConfig = detectionSettings.toDetectorConfig(david303ttl::wfcTTL::core::constants::kDefaultSampleRate);
    config.selectionConfig = selectionSettings.toSelectorConfig();
    config.selectionConfig.chainMultiplier = chainMultiplier;
    config.packagingConfig = exportSettings.toPackagerConfig(root, exportId, selectionSettings.targetCount);
    config.packagingConfig.chainMultiplier = chainMultiplier;
    config.sessionId = sessionId;
    config.sourceFile = sourceFile;
    config.runSeed = runSeed;
    config.deterministicMode = true;
    return config;
}

}

#endif
