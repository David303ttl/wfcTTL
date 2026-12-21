// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/commands/select_command.h"

#include <chrono>

#include "core/constants.h"
#include "pipeline/command_utils.h"

namespace david303ttl::wfcTTL::pipeline {

core::Result<CommandResult> SelectCommand::execute(CommandContext &context)
{
    const auto startedAt = std::chrono::steady_clock::now();
    if (!context.detectionResult.has_value())
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    auto config = context.selectionConfig;
    config.seed = static_cast<int>(context.seedSelect & 0x7fffffffU);
    const auto cancelRequested = [&context]() {
        return context.cancelToken != nullptr && context.cancelToken->isCancelled();
    };
    auto candidates = makeSelectionCandidates(*context.detectionResult, context.monoBuffer, cancelRequested);
    if (!candidates)
    {
        return candidates.error();
    }
    const auto selection = selector_.run(candidates.value(), config, cancelRequested);
    if (!selection)
    {
        return selection.error();
    }

    context.selectionResult = selection.value();

    CommandResult result;
    result.success = true;
    result.elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startedAt).count();
    return result;
}

ValidationResult SelectCommand::validate(const CommandContext &context) const
{
    ValidationResult result;
    const auto validation = selection::validateConfig(context.selectionConfig);
    if (!validation)
    {
        result.addError("selection", validation.error().message);
    }
    return result;
}

float SelectCommand::progressWeight() const noexcept
{
    return core::constants::kPipelineProgressSelectWeight;
}

}
