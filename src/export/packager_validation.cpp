// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/packager_internal.h"

#include <string>
#include <system_error>

#include "core/constants.h"
#include "core/diagnostic_log.h"
#include "core/error.h"
#include "core/numeric_utils.h"
#include "core/storage_utils.h"
#include "pipeline/pipeline_constants.h"

namespace david303ttl::wfcTTL::exporting {

namespace {

using core::ErrorCode;

constexpr wchar_t kStagingDirName[] = L".wfc_staging";
constexpr uint64_t kPreflightMetadataReserveBytes = 1ULL << 20;
constexpr wchar_t kPreflightProbeFileName[] = L".wfc_write_probe.tmp";
}

[[nodiscard]] core::Result<ExportPlan> buildPlan(const PackagingConfig &config)
{
    if (config.outputRoot.empty() || config.exportId.empty())
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    ExportPlan plan;
    const auto resolvedId = core::storage::resolveCollisionId(config.outputRoot, config.exportId);
    if (!resolvedId)
    {
        return resolvedId.error();
    }
    plan.resolvedExportId = resolvedId.value();
    const auto exportDir = core::storage::joinName(config.outputRoot, plan.resolvedExportId, ErrorCode::ExportWriteFailed);
    const auto stagingDir =
        core::storage::joinName(config.outputRoot / kStagingDirName, plan.resolvedExportId, ErrorCode::ExportWriteFailed);
    if (!exportDir || !stagingDir)
    {
        return exportDir ? stagingDir.error() : exportDir.error();
    }
    plan.exportDir = exportDir.value();
    plan.stagingDir = stagingDir.value();
    plan.stagingExportJson = plan.stagingDir / pipeline::constants::makeJsonFileName("export");
    return plan;
}

[[nodiscard]] core::Result<void> validatePackagingSettings(const PackagingConfig &config)
{
    if (!core::storage::isSafeGeneratedId(config.exportId))
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    if (core::constants::findExportRate(config.sampleRate) == nullptr)
    {
        return core::Error{ErrorCode::InvalidArgument, "Choose a supported export sample rate."};
    }

    if (!core::constants::isSupportedExportFrameLength(config.frameLength, config.sampleRate))
    {
        return core::Error{ErrorCode::InvalidArgument, "Choose a supported export frame length."};
    }

    if (!core::constants::isSupportedExportFrameCount(config.targetCount))
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }
    if (config.chainMultiplier < core::constants::kSelectionChainMultiplierMin ||
        config.chainMultiplier > core::constants::kSelectionChainMultiplierMax)
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    const auto normalizationValidation = validateNormalizationPolicy(config.normalizationPolicy);
    if (!normalizationValidation)
    {
        return normalizationValidation.error();
    }

    return {};
}

[[nodiscard]] core::Result<void> validateConfig(const PackagingConfig &config,
                                                const std::vector<CycleInput> &selectedCycles)
{
    const auto settingsValidation = validatePackagingSettings(config);
    if (!settingsValidation)
    {
        return settingsValidation.error();
    }

    const auto requestedTotal = static_cast<size_t>(config.targetCount * config.chainMultiplier);
    if (selectedCycles.size() < requestedTotal)
    {
        return core::makeError(ErrorCode::UnderfilledSelectionExportBlocked);
    }

    for (const auto &cycle : selectedCycles)
    {
        if (!core::allFinite(cycle.samples))
        {
            return core::makeError(ErrorCode::ExportWriteFailed);
        }
    }

    return {};
}

[[nodiscard]] core::Result<void> preflightExportRoot(const PackagingConfig &config)
{
    const auto ensureRoot = core::storage::ensureDirectory(config.outputRoot, ErrorCode::ExportWriteFailed);
    if (!ensureRoot)
    {
        return ensureRoot.error();
    }

    const auto requestedTotal = static_cast<uint64_t>(config.targetCount * config.chainMultiplier);
    const auto outputsPerFrame = config.writeTargetLengthCycles ? 2U : 1U;
    const auto estimatedAudioBytes =
        requestedTotal * outputsPerFrame * static_cast<uint64_t>(config.frameLength) * sizeof(int16_t);
    std::error_code spaceError;
    const auto spaceInfo = std::filesystem::space(config.outputRoot, spaceError);
    if (!spaceError && spaceInfo.available < (estimatedAudioBytes + kPreflightMetadataReserveBytes))
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    const auto probePath = config.outputRoot / kStagingDirName / kPreflightProbeFileName;
    const auto ensureProbeParent = core::storage::ensureDirectory(probePath.parent_path(), ErrorCode::ExportWriteFailed);
    if (!ensureProbeParent)
    {
        return ensureProbeParent.error();
    }
    const auto writeProbe = core::storage::writeUtf8NoBom(probePath, "probe\n", ErrorCode::ExportWriteFailed);
    if (!writeProbe)
    {
        return writeProbe.error();
    }
    const auto removeProbe = core::storage::removeIfExists(probePath, ErrorCode::ExportWriteFailed);
    if (!removeProbe)
    {
        return removeProbe.error();
    }

    return {};
}

[[nodiscard]] core::Result<void> commitPlan(const ExportPlan &plan)
{
    const auto ec = core::storage::renameWithRetry(plan.stagingDir, plan.exportDir);
    if (ec)
    {
        core::diagnostics::write(core::diagnostics::Level::Error, "export",
                                 "commit failed: system error " + std::to_string(ec.value()));
        return core::makeError(ErrorCode::StorageCommitFailed);
    }
    return {};
}

}
