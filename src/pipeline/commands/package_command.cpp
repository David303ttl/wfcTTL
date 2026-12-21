// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/commands/package_command.h"

#include <chrono>

#include "core/constants.h"
#include "pipeline/command_utils.h"
#include "pipeline/library_index.h"

namespace david303ttl::wfcTTL::pipeline {

core::Result<CommandResult> PackageCommand::execute(CommandContext &context)
{
    const auto startedAt = std::chrono::steady_clock::now();

    if (!context.detectionResult.has_value() || !context.selectionResult.has_value())
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    const auto exportCycles = makeExportCycles(context.monoBuffer, *context.detectionResult,
                                               *context.selectionResult, context.sourcePath);
    const auto &packagingConfig = context.packagingConfig;

    const CancellationToken standaloneToken;
    const auto &cancelToken = context.cancelToken != nullptr ? *context.cancelToken : standaloneToken;
    const auto packaged = packager_.run(exportCycles, packagingConfig, cancelToken);
    if (!packaged)
    {
        return packaged.error();
    }
    context.packageResult = packaged.value();

    CommandResult result;
    result.success = true;
    result.elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startedAt).count();
    return result;
}

ValidationResult PackageCommand::validate(const CommandContext &context) const
{
    ValidationResult result;
    if (context.packagingConfig.outputRoot.empty())
    {
        result.addError("outputRoot", "Choose an export folder.");
    }
    const auto settings = exporting::validatePackagingSettings(context.packagingConfig);
    if (!settings)
    {
        result.addError("packaging", settings.error().message != nullptr ? settings.error().message
                                                                           : "Export settings are invalid.");
    }
    return result;
}

float PackageCommand::progressWeight() const noexcept
{
    return core::constants::kPipelineProgressExportWeight;
}

}
