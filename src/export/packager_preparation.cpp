// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/packager_internal.h"

#include <utility>

#include "core/error.h"
#include "core/numeric_utils.h"
#include "dsp/loop_preparation.h"
#include "export/normalization_policy.h"

namespace david303ttl::wfcTTL::exporting {

[[nodiscard]] core::Result<PreparedFrame> prepareFrame(const CycleInput &cycle, const PackagingConfig &config)
{
    if (!core::allFinite(cycle.samples))
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }

    dsp::LoopPreparationConfig prepConfig;
    prepConfig.sourceSampleRate = config.sampleRate;
    prepConfig.targetSampleRate = config.sampleRate;
    prepConfig.targetFrameLength = config.frameLength;
    prepConfig.resamplerPolicy = config.resamplerPolicy;
    prepConfig.phaseAlign = true;
    prepConfig.removeDc = true;

    dsp::LoopPreparationReport report;
    auto result = dsp::prepareLoopForPlaybackOrExport(cycle.samples, prepConfig, &report);

    if (!result)
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }

    auto prepared = std::move(result.value());
    applyNormalizationPolicyInPlace(prepared, config.normalizationPolicy);

    if (!core::allFinite(prepared))
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }

    return PreparedFrame{cycle.cycleId, std::move(prepared), report};
}

}
