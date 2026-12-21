// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "selection/selector.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>

#include "core/constants.h"
#include "core/error.h"
#include "selection/selector_preparation.h"
#include "selection/selector_strategies.h"

namespace david303ttl::wfcTTL::selection {

bool UniqueShapes::accept(std::span<const float> samples, const std::function<bool()> &cancelled)
{
    if (limit_ >= core::constants::kSelectionRangeMax)
    {
        return true;
    }
    const auto shape = dsp::makeCycleShape(samples);
    for (auto it = retained_.rbegin(); it != retained_.rend(); ++it)
    {
        if ((cancelled && cancelled()) || dsp::cycleSimilarity(shape, *it) >= limit_)
        {
            return false;
        }
    }
    retained_.push_back(shape);
    return true;
}

namespace {

using core::ErrorCode;

[[nodiscard]] int requestedSelectionCount(const Config& config) noexcept
{
    const auto baseTarget = std::clamp(config.targetCount, core::constants::kSelectionTargetCountMin,
                                       core::constants::kSelectionTargetCountMax);
    const auto chainMultiplier =
        std::clamp(config.chainMultiplier, core::constants::kSelectionChainMultiplierMin,
                   core::constants::kSelectionChainMultiplierMax);
    return baseTarget * chainMultiplier;
}

}

core::Result<Result> Selector::run(std::span<const Candidate> candidates, const Config &config,
                                   const std::function<bool()> &cancelRequested) const
{
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(ErrorCode::OperationCancelled);
    }

    Result result;

    if (config.targetCount <= 0)
    {
        return result;
    }

    if (const auto validation = validateConfig(config); !validation)
    {
        return validation.error();
    }

    std::mt19937 rng(static_cast<uint32_t>(config.seed));

    auto prepared = detail::prepareInputs(candidates, config, cancelRequested);
    if (!prepared)
    {
        return prepared.error();
    }
    auto preparedInputs = std::move(prepared.value());
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(ErrorCode::OperationCancelled);
    }

    if (preparedInputs.candidates.empty())
    {
        result.underfilledExportBlocked = true;
        return result;
    }

    const auto requestedCount = requestedSelectionCount(config);
    const auto maxSelectable = std::min(requestedCount, static_cast<int>(preparedInputs.candidates.size()));

    detail::Picks picks(preparedInputs, cancelRequested);
    if (config.strategy == Strategy::ThresholdUnique)
    {
        detail::selectThresholdUnique(picks, config, maxSelectable, rng);
    }
    else
    {
        detail::selectMaxMin(picks, maxSelectable, rng);
    }
    if (picks.cancelled())
    {
        return core::makeError(ErrorCode::OperationCancelled);
    }

    const auto selected = picks.inSourceOrder();
    result.underfilledExportBlocked = !config.unbounded && static_cast<int>(selected.size()) < requestedCount;

    result.selectedIndices.reserve(selected.size());
    for (const auto selectedIndex : selected)
    {
        const auto originalIndex = preparedInputs.candidates[selectedIndex].source.originalIndex;
        result.selectedIndices.push_back(originalIndex);
    }

    result.closestPairSimilarity = picks.closestPairSimilarity();
    return result;
}

}
