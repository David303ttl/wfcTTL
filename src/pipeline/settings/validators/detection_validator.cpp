// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings/validators/detection_validator.h"

#include <string>

#include "pipeline/settings/validators/validation_helpers.h"

namespace david303ttl::wfcTTL::pipeline::settings::validators
{

namespace constants = core::constants;

ValidationResult DetectionValidator::validate(const ui::DetectionSettings &settings) const noexcept
{
    using detail::requireInBounds;

    ValidationResult result;
    requireInBounds(result, "minCycleLength", settings.minCycleLength,
                    constants::kDetectionMinCycleLengthMin, constants::kDetectionMinCycleLengthMax);
    requireInBounds(result, "maxCycleLength", settings.maxCycleLength,
                    constants::kDetectionMaxCycleLengthMin, constants::kDetectionMaxCycleLengthMax);
    requireInBounds(result, "cycleLengthTolerance", settings.cycleLengthTolerance,
                    constants::kDetectionCycleLengthToleranceMin,
                    constants::kDetectionCycleLengthToleranceMax);
    requireInBounds(result, "zcHysteresisRatio", settings.zcHysteresisRatio,
                    constants::kDetectionZcHysteresisRatioMin,
                    constants::kDetectionZcHysteresisRatioMax);
    requireInBounds(result, "consensusThreshold", settings.consensusThreshold,
                    constants::kDetectionConsensusThresholdMin,
                    constants::kDetectionConsensusThresholdMax);
    requireInBounds(result, "minCycleRms", settings.minCycleRms,
                    constants::kDetectionMinCycleRmsMin, constants::kDetectionMinCycleRmsMax);
    requireInBounds(result, "maxBoundaryOffset", settings.maxBoundaryOffset,
                    constants::kDetectionMaxBoundaryOffsetMin,
                    constants::kDetectionMaxBoundaryOffsetMax);
    requireInBounds(result, "maxCyclesModeC", settings.maxCyclesModeC,
                    constants::kDetectionMaxCyclesModeCMin, constants::kDetectionMaxCyclesModeCMax);

    if (settings.minCycleLength > settings.maxCycleLength)
    {
        result.addError("maxCycleLength", "Must be at least minCycleLength (" +
                                              std::to_string(settings.minCycleLength) + ").");
    }
    return result;
}

bool DetectionValidator::clampToValid(ui::DetectionSettings &settings,
                                      LoadDiagnostics &diagnostics) const
{
    using detail::clampToBounds;

    bool changed = false;
    changed |= clampToBounds(settings.minCycleLength, constants::kDetectionMinCycleLengthMin,
                             constants::kDetectionMinCycleLengthMax, diagnostics,
                             "detection.minCycleLength");

    if (settings.maxCycleLength < settings.minCycleLength)
    {
        diagnostics.addClamped("detection.maxCycleLength",
                               "adjusted to match minCycleLength: " +
                                   std::to_string(settings.minCycleLength));
        settings.maxCycleLength = settings.minCycleLength;
        changed = true;
    }
    else
    {
        changed |= clampToBounds(settings.maxCycleLength, constants::kDetectionMaxCycleLengthMin,
                                 constants::kDetectionMaxCycleLengthMax, diagnostics,
                                 "detection.maxCycleLength");
    }

    changed |=
        clampToBounds(settings.cycleLengthTolerance, constants::kDetectionCycleLengthToleranceMin,
                      constants::kDetectionCycleLengthToleranceMax, diagnostics,
                      "detection.cycleLengthTolerance");
    changed |= clampToBounds(settings.zcHysteresisRatio, constants::kDetectionZcHysteresisRatioMin,
                             constants::kDetectionZcHysteresisRatioMax, diagnostics,
                             "detection.zcHysteresisRatio");
    changed |= clampToBounds(
        settings.consensusThreshold, constants::kDetectionConsensusThresholdMin,
        constants::kDetectionConsensusThresholdMax, diagnostics, "detection.consensusThreshold");
    changed |=
        clampToBounds(settings.minCycleRms, constants::kDetectionMinCycleRmsMin,
                      constants::kDetectionMinCycleRmsMax, diagnostics, "detection.minCycleRms");
    changed |= clampToBounds(settings.maxBoundaryOffset, constants::kDetectionMaxBoundaryOffsetMin,
                             constants::kDetectionMaxBoundaryOffsetMax, diagnostics,
                             "detection.maxBoundaryOffset");
    changed |= clampToBounds(settings.maxCyclesModeC, constants::kDetectionMaxCyclesModeCMin,
                             constants::kDetectionMaxCyclesModeCMax, diagnostics,
                             "detection.maxCyclesModeC");
    return changed;
}

}
