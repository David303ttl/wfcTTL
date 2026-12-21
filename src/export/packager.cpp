// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/packager.h"
#include "export/packager_internal.h"

#include <optional>

#include "core/error.h"
#include "core/storage_utils.h"
#include "pipeline/pipeline_constants.h"

namespace david303ttl::wfcTTL::exporting {

using core::ErrorCode;

core::Result<PackageResult> Packager::run(const std::vector<CycleInput> &selectedCycles,
                                          const PackagingConfig &config,
                                          const pipeline::CancellationToken &cancelToken) const
{
    const auto configValidation = validateConfig(config, selectedCycles);
    if (!configValidation)
    {
        return configValidation.error();
    }

    const auto rootLock = core::storage::ExclusiveFileLock::acquire(
        config.outputRoot / L".wfc_lock", ErrorCode::StorageCommitFailed);
    if (!rootLock)
    {
        return rootLock.error();
    }

    const auto preflight = preflightExportRoot(config);
    if (!preflight)
    {
        return preflight.error();
    }

    const auto planResult = buildPlan(config);
    if (!planResult)
    {
        return planResult.error();
    }
    const auto plan = planResult.value();
    const auto stagingRoot = plan.stagingDir.parent_path();
    const auto failAndCleanup = [&stagingRoot](const core::Error &error) -> core::Result<PackageResult> {
        static_cast<void>(core::storage::removeIfExists(stagingRoot));
        return error;
    };

    const auto cleanupStage = core::storage::removeIfExists(stagingRoot);
    if (!cleanupStage)
    {
        return cleanupStage.error();
    }

    const auto stageExportDirs = core::storage::ensureDirectory(plan.stagingDir / kChainsDirName);
    if (!stageExportDirs)
    {
        return stageExportDirs.error();
    }

    const auto requestedTotal = static_cast<size_t>(config.targetCount * config.chainMultiplier);
    std::vector<PreparedFrame> preparedFrames;
    preparedFrames.reserve(requestedTotal);

    for (size_t index = 0; index < requestedTotal; ++index)
    {
        if (cancelToken.isCancelled())
        {
            return failAndCleanup(core::makeError(ErrorCode::OperationCancelled));
        }

        const auto prepared = prepareFrame(selectedCycles[index], config);
        if (!prepared)
        {
            return failAndCleanup(prepared.error());
        }

        preparedFrames.push_back(prepared.value());
    }

    PackageResult result;
    result.resolvedExportId = plan.resolvedExportId;
    result.packagingDiagnostics.exportIdCollisionResolved = plan.resolvedExportId != config.exportId;
    result.packagingDiagnostics.requestedFrames = requestedTotal;
    result.packagingDiagnostics.preparedFrames = preparedFrames.size();
    if (result.packagingDiagnostics.exportIdCollisionResolved)
    {
        result.diagnostics.push_back("Export ID collision resolved to: " + plan.resolvedExportId);
    }

    pipeline::BatchOperationReporting::BatchOperationSummary batchSummary;
    batchSummary.totalFiles = static_cast<int>(config.chainMultiplier);

    auto chainArtifacts = writeChainArtifacts(plan, config, preparedFrames, cancelToken, batchSummary);
    if (!chainArtifacts)
    {
        return failAndCleanup(chainArtifacts.error());
    }
    const auto chainOutcome = std::move(chainArtifacts.value());
    if (chainOutcome.chainRelativePaths.empty())
    {
        return failAndCleanup(core::makeError(ErrorCode::ExportWriteFailed));
    }

    std::optional<TargetLengthCycleWriteOutcome> targetOutcome;
    if (config.writeTargetLengthCycles)
    {
        auto written =
            writeTargetLengthCycles(plan, config, selectedCycles, preparedFrames, cancelToken, batchSummary);
        if (!written)
        {
            return failAndCleanup(written.error());
        }
        targetOutcome = std::move(written.value());
        batchSummary.totalFiles += static_cast<int>(targetOutcome->files.size());
    }

    ExportManifestInputs manifestInputs;
    manifestInputs.resolvedExportId = plan.resolvedExportId;
    manifestInputs.selectedCycles = &selectedCycles;
    manifestInputs.chains = &chainOutcome;
    manifestInputs.targetLengthCycles = targetOutcome.has_value() ? &(*targetOutcome) : nullptr;
    manifestInputs.prepStats = aggregatePreparationStats(preparedFrames);
    const auto exportJson = core::storage::writeUtf8NoBom(plan.stagingExportJson,
                                                          buildExportJson(config, manifestInputs),
                                                          ErrorCode::ExportWriteFailed);
    if (!exportJson)
    {
        return failAndCleanup(exportJson.error());
    }

    const auto commit = commitPlan(plan);
    if (!commit)
    {
        return failAndCleanup(commit.error());
    }
    static_cast<void>(core::storage::removeIfExists(stagingRoot));

    result.exportDir = plan.exportDir;
    result.exportJsonPath = plan.exportDir / pipeline::constants::makeJsonFileName("export");
    result.chainCycleIds = chainOutcome.chainCycleIds;
    result.packagingDiagnostics.chainFilesWritten = chainOutcome.chainRelativePaths.size();
    result.packagingDiagnostics.estimatedBytesWritten += chainOutcome.bytesWritten;
    for (const auto &relative : chainOutcome.chainRelativePaths)
    {
        result.chainFiles.push_back(plan.exportDir / relative);
    }
    if (targetOutcome.has_value())
    {
        for (const auto &relative : targetOutcome->relativePaths)
        {
            result.targetLengthCycleFiles.push_back(plan.exportDir / relative);
        }
        result.packagingDiagnostics.targetLengthCyclesWritten = targetOutcome->relativePaths.size();
        result.packagingDiagnostics.estimatedBytesWritten += targetOutcome->bytesWritten;
    }

    result.diagnostics.push_back("Prepared frames: " + std::to_string(preparedFrames.size()));
    result.diagnostics.push_back("Estimated PCM bytes written: " +
                                 std::to_string(result.packagingDiagnostics.estimatedBytesWritten));
    if (batchSummary.failedFiles > 0 && batchSummary.successfulFiles > 0)
    {
        result.partialSuccess = true;
        result.partialSummary = pipeline::BatchOperationReporting::generatePartialSuccessSummary(batchSummary);
        result.diagnostics.push_back(result.partialSummary);
    }

    return result;
}

}
