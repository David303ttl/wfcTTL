// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings/validators/selection_validator.h"

#include <optional>
#include <string>
#include <utility>

#include "pipeline/settings/validators/validation_helpers.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline::settings::validators
{

namespace constants = core::constants;

ValidationResult SelectionValidator::validate(const ui::SelectionSettings &settings) const noexcept
{
    using detail::requireInBounds;

    ValidationResult result;
    requireInBounds(result, "targetCount", settings.targetCount,
                    constants::kSelectionTargetCountMin, constants::kSelectionTargetCountMax);
    requireInBounds(result, "chainLimit", settings.chainLimit,
                    constants::kSelectionChainMultiplierMin,
                    constants::kSelectionChainMultiplierMax);
    requireInBounds(result, "numBins", settings.numBins, constants::kSelectionNumBinsMin,
                    constants::kSelectionNumBinsMax);
    requireInBounds(result, "similarityLimit", settings.similarityLimit,
                    constants::kSelectionSimilarityLimitMin,
                    constants::kSelectionSimilarityLimitMax);

    if (settings.numBins > settings.targetCount)
    {
        result.addInfo("numBins", "numBins (" + std::to_string(settings.numBins) +
                                      ") is greater than targetCount (" +
                                      std::to_string(settings.targetCount) +
                                      "). This may result in uneven bin distribution.");
    }

    const auto selectorValidation = selection::validateConfig(settings.toSelectorConfig());
    if (!selectorValidation)
    {
        result.addError("selection", selectorValidation.error().message);
    }

    return result;
}

bool SelectionValidator::clampToValid(ui::SelectionSettings &settings,
                                      LoadDiagnostics &diagnostics) const
{
    using detail::clampToBounds;

    bool changed = false;

    changed |=
        clampToBounds(settings.targetCount, constants::kSelectionTargetCountMin,
                      constants::kSelectionTargetCountMax, diagnostics, "selection.targetCount");

    changed |=
        clampToBounds(settings.chainLimit, constants::kSelectionChainMultiplierMin,
                      constants::kSelectionChainMultiplierMax, diagnostics, "selection.chainLimit");

    changed |= clampToBounds(settings.numBins, constants::kSelectionNumBinsMin,
                             constants::kSelectionNumBinsMax, diagnostics, "selection.numBins");

    changed |= clampToBounds(settings.similarityLimit, constants::kSelectionSimilarityLimitMin,
                             constants::kSelectionSimilarityLimitMax, diagnostics,
                             "selection.similarityLimit");

    if (settings.prefilterRules.minConfidence.has_value())
    {
        changed |= clampToBounds(*settings.prefilterRules.minConfidence,
                                 constants::kSelectionRangeMin, constants::kSelectionRangeMax,
                                 diagnostics, "selection.prefilterRules.minConfidence");
    }

    const auto clearInvalidRange =
        [&](std::optional<std::pair<float, float>> &range, const char *fieldName)
    {
        if (selection::isValidFrequencyRange(range))
        {
            return false;
        }
        diagnostics.addClamped(fieldName, "cleared invalid range");
        range.reset();
        return true;
    };

    changed |= clearInvalidRange(settings.prefilterRules.centroidRangeHz,
                                 "selection.prefilterRules.centroidRangeHz");
    changed |=
        clearInvalidRange(settings.prefilterRules.f0RangeHz, "selection.prefilterRules.f0RangeHz");

    return changed;
}

}
