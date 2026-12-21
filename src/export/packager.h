// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_EXPORT_PACKAGER_H
#define DAVID303TTL_WFCTTL_EXPORT_PACKAGER_H

#include <filesystem>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/constants.h"
#include "core/result.h"
#include "export/normalization_policy.h"
#include "pipeline/library_index.h"
#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::exporting {

enum class ResamplerPolicy
{
    HighQualityBandlimited,
    LinearFallback
};

enum class DitherMode
{
    Tpdf,
    None
};

struct CycleFeatures
{
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float rms{0.0f};
    float spectralFlatness{0.0f};
    float oddEvenRatio{0.0f};
    float spectralRolloffHz{0.0f};
    float spectralBandwidthHz{0.0f};
};

struct CycleInput
{
    int cycleId{0};
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    std::vector<float> samples;
    CycleFeatures features;
    std::string libraryKey;
    std::filesystem::path sourceFile;
};

struct PackagingConfig
{
    int frameLength{core::constants::kDigitaktFrameLenC3};
    int targetCount{core::constants::kDefaultTargetCount};
    int chainMultiplier{core::constants::kDefaultChainMultiplier};
    std::filesystem::path outputRoot;
    std::string exportId;
    int sampleRate{core::constants::kDefaultSampleRate};
    ResamplerPolicy resamplerPolicy{ResamplerPolicy::HighQualityBandlimited};
    DitherMode ditherMode{DitherMode::Tpdf};
    NormalizationPolicy normalizationPolicy{};
    bool writeTargetLengthCycles{false};
    std::string cycleFilenameTemplate{"cycle_{group}{id}"};
    std::optional<ui::WorkingRegionSnapshot> workingRegion{};
};

struct PackageResult
{
    struct Diagnostics
    {
        bool exportIdCollisionResolved{false};
        size_t requestedFrames{0};
        size_t preparedFrames{0};
        size_t chainFilesWritten{0};
        size_t targetLengthCyclesWritten{0};
        uint64_t estimatedBytesWritten{0};
    };

    std::string resolvedExportId;
    std::filesystem::path exportDir;
    std::filesystem::path exportJsonPath;
    std::vector<std::filesystem::path> chainFiles;
    std::vector<std::filesystem::path> targetLengthCycleFiles;
    std::vector<std::vector<int>> chainCycleIds;
    std::vector<std::string> diagnostics;
    bool partialSuccess{false};
    std::string partialSummary;
    Diagnostics packagingDiagnostics;
};

[[nodiscard]] core::Result<void> validatePackagingSettings(const PackagingConfig &config);

class Packager
{
  public:
    core::Result<PackageResult> run(const std::vector<CycleInput> &selectedCycles,
                                    const PackagingConfig &config,
                                    const pipeline::CancellationToken &cancelToken) const;
};

}

#endif
