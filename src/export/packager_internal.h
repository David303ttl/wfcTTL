// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_EXPORT_PACKAGER_INTERNAL_H
#define DAVID303TTL_WFCTTL_EXPORT_PACKAGER_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"
#include "dsp/loop_preparation.h"
#include "export/packager.h"
#include "pipeline/library/batch_operation_reporting.h"

namespace david303ttl::wfcTTL::exporting {

inline constexpr wchar_t kChainsDirName[] = L"chains";
inline constexpr wchar_t kTargetLengthCyclesDirName[] = L"cycles";

struct ExportPlan
{
    std::filesystem::path exportDir;
    std::filesystem::path stagingDir;
    std::filesystem::path stagingExportJson;
    std::string resolvedExportId;
};

struct PreparedFrame
{
    int cycleId{0};
    std::vector<float> samples;
    dsp::LoopPreparationReport preparationReport;
};

struct PreparationStats
{
    size_t totalFrames{0};
    size_t framesWithDcRemoved{0};
    size_t framesWithPhaseAligned{0};
    size_t framesWithFallbackResampler{0};
    size_t totalInputLength{0};
    size_t totalOutputLength{0};
};

struct ChainArtifactWriteOutcome
{
    std::vector<std::filesystem::path> chainFiles;
    std::vector<std::vector<int>> chainCycleIds;
    std::vector<std::filesystem::path> chainRelativePaths;
    std::vector<size_t> chainIndices;
    uint64_t bytesWritten{0};
};

struct TargetLengthCycleWriteOutcome
{
    std::vector<std::filesystem::path> files;
    std::vector<std::filesystem::path> relativePaths;
    std::vector<size_t> cycleIndices;
    uint64_t bytesWritten{0};
};

[[nodiscard]] core::Result<ExportPlan> buildPlan(const PackagingConfig &config);
[[nodiscard]] core::Result<void> validateConfig(const PackagingConfig &config,
                                                const std::vector<CycleInput> &selectedCycles);
[[nodiscard]] core::Result<void> preflightExportRoot(const PackagingConfig &config);
[[nodiscard]] core::Result<void> commitPlan(const ExportPlan &plan);

[[nodiscard]] core::Result<ChainArtifactWriteOutcome> writeChainArtifacts(
    const ExportPlan &plan, const PackagingConfig &config,
    const std::vector<PreparedFrame> &preparedFrames,
    const pipeline::CancellationToken &cancelToken,
    pipeline::BatchOperationReporting::BatchOperationSummary &batchSummary);

[[nodiscard]] core::Result<TargetLengthCycleWriteOutcome> writeTargetLengthCycles(
    const ExportPlan &plan, const PackagingConfig &config, const std::vector<CycleInput> &selectedCycles,
    const std::vector<PreparedFrame> &preparedFrames, const pipeline::CancellationToken &cancelToken,
    pipeline::BatchOperationReporting::BatchOperationSummary &batchSummary);

[[nodiscard]] std::string framePrefix(int frameLength);
[[nodiscard]] std::filesystem::path chainFileName(int frameLength, int targetCount, int chainIndex);
[[nodiscard]] core::Result<PreparedFrame> prepareFrame(const CycleInput &cycle, const PackagingConfig &config);
[[nodiscard]] core::Result<void> writeWavFile(const std::filesystem::path &path,
                                              const std::vector<float> &samples,
                                              const PackagingConfig &config);

[[nodiscard]] std::string tuningName(int frameLength);
[[nodiscard]] PreparationStats aggregatePreparationStats(const std::vector<PreparedFrame> &frames);
struct ExportManifestInputs
{
    std::string resolvedExportId;
    const std::vector<CycleInput> *selectedCycles{nullptr};
    const ChainArtifactWriteOutcome *chains{nullptr};
    const TargetLengthCycleWriteOutcome *targetLengthCycles{nullptr};
    PreparationStats prepStats;
};

[[nodiscard]] std::string buildExportJson(const PackagingConfig &config, const ExportManifestInputs &inputs);

}

#endif
