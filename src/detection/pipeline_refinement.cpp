// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/pipeline_refinement.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/constants.h"

namespace david303ttl::wfcTTL::detection::pipeline {

namespace {

constexpr size_t kMinAnchorsPerWalkRun = 2U;
constexpr size_t kSinglePeriodEntryCount = 1U;
constexpr size_t kCancellationPollEntries = 4096U;

[[nodiscard]] bool cancellationRequested(const std::function<bool()> &cancelRequested)
{
    return cancelRequested && cancelRequested();
}

[[nodiscard]] core::Result<float> computeWalkAdaptiveTolerance(
    const std::vector<std::vector<detail::VoicedRun>> &runsByRegion, const Config &config,
    const std::function<bool()> &cancelRequested)
{
    if (!config.adaptiveTolerance)
    {
        return config.cycleLengthTolerance;
    }

    float maxDeviation = 0.0f;
    size_t visited = 0U;
    for (const auto &regionRuns : runsByRegion)
    {
        for (const auto &run : regionRuns)
        {
            if (visited++ % kCancellationPollEntries == 0U && cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            if (run.periods.size() < kMinAnchorsPerWalkRun)
            {
                continue;
            }

            std::vector<float> runPeriods;
            runPeriods.reserve(run.periods.size());
            for (const auto &local : run.periods)
            {
                if (visited++ % kCancellationPollEntries == 0U && cancellationRequested(cancelRequested))
                {
                    return core::makeError(core::ErrorCode::OperationCancelled);
                }
                runPeriods.push_back(local.periodSamples);
            }
            const float medianPeriod = detail::medianOf(std::move(runPeriods));
            if (medianPeriod <= core::constants::kZeroFloat)
            {
                continue;
            }

            for (const auto &local : run.periods)
            {
                if (visited++ % kCancellationPollEntries == 0U && cancellationRequested(cancelRequested))
                {
                    return core::makeError(core::ErrorCode::OperationCancelled);
                }
                const float deviation =
                    std::abs(local.periodSamples - medianPeriod) /
                    std::max(medianPeriod, core::constants::kEpsilon);
                maxDeviation = std::max(maxDeviation, deviation);
            }
        }
    }

    const float adapted = std::max(
        config.cycleLengthTolerance,
        std::min(core::constants::kDetectionAdaptiveToleranceMultiplierMax * config.cycleLengthTolerance,
                 maxDeviation));
    return std::clamp(adapted, core::constants::kDetectionCycleLengthToleranceMin,
                      core::constants::kDetectionCycleLengthToleranceMax);
}

[[nodiscard]] double interpolateRunPeriod(const detail::VoicedRun &run, const int sample) noexcept
{
    if (run.periods.empty())
    {
        return 0.0;
    }
    if (run.periods.size() == kSinglePeriodEntryCount || sample <= run.periods.front().centerSample)
    {
        return static_cast<double>(run.periods.front().periodSamples);
    }
    if (sample >= run.periods.back().centerSample)
    {
        return static_cast<double>(run.periods.back().periodSamples);
    }

    const auto upperIt = std::upper_bound(
        run.periods.begin(), run.periods.end(), sample,
        [](const int pos, const detail::LocalPeriod &entry) { return pos < entry.centerSample; });
    if (upperIt == run.periods.begin())
    {
        return static_cast<double>(run.periods.front().periodSamples);
    }
    if (upperIt == run.periods.end())
    {
        return static_cast<double>(run.periods.back().periodSamples);
    }

    const auto &left = *(upperIt - 1);
    const auto &right = *upperIt;
    const int span = right.centerSample - left.centerSample;
    if (span <= 0)
    {
        return static_cast<double>(left.periodSamples);
    }
    const double t = static_cast<double>(sample - left.centerSample) / static_cast<double>(span);
    return static_cast<double>(left.periodSamples) +
           t * static_cast<double>(right.periodSamples - left.periodSamples);
}

[[nodiscard]] std::optional<size_t> findNearestAnchorIndex(const std::vector<int> &anchors,
                                                           const size_t minIndex, const size_t endIndex,
                                                           const int target, const int maxDistance) noexcept
{
    if (minIndex >= endIndex)
    {
        return std::nullopt;
    }

    const auto beginIt = anchors.begin() + static_cast<std::ptrdiff_t>(minIndex);
    const auto endIt = anchors.begin() + static_cast<std::ptrdiff_t>(endIndex);
    const auto lb = std::lower_bound(beginIt, endIt, target);

    std::optional<size_t> bestIdx;
    int bestDistance = maxDistance + 1;

    const auto consider = [&](const std::vector<int>::const_iterator it) {
        const int dist = std::abs(*it - target);
        if (dist > maxDistance)
        {
            return;
        }
        const auto idx = static_cast<size_t>(it - anchors.begin());
        if (!bestIdx.has_value() || dist < bestDistance || (dist == bestDistance && idx < *bestIdx))
        {
            bestDistance = dist;
            bestIdx = idx;
        }
    };

    if (lb != beginIt)
    {
        consider(lb - 1);
    }
    if (lb != endIt)
    {
        consider(lb);
    }

    return bestIdx;
}

}

core::Result<detail::BoundaryWalkResult> walkVoicedRunBoundaries(
    const std::vector<std::vector<detail::VoicedRun>> &runsByRegion,
    const std::vector<std::vector<int>> &anchorsByRegion,
    const Config &config, const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    detail::BoundaryWalkResult result;
    const auto tolerance = computeWalkAdaptiveTolerance(runsByRegion, config, cancelRequested);
    if (!tolerance)
    {
        return tolerance.error();
    }
    result.effectiveCycleLengthTolerance = tolerance.value();
    result.usedAdaptiveTolerance = config.adaptiveTolerance;

    const size_t regionCount = std::min(runsByRegion.size(), anchorsByRegion.size());

    for (size_t regionIdx = 0U; regionIdx < regionCount; ++regionIdx)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto &runs = runsByRegion[regionIdx];
        const auto &anchors = anchorsByRegion[regionIdx];
        for (size_t anchorIdx = 0U; anchorIdx < anchors.size(); ++anchorIdx)
        {
            if (anchorIdx % kCancellationPollEntries == 0U && cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            ++result.candidateAnchorCount;
        }
        if (anchors.size() < kMinAnchorsPerWalkRun)
        {
            continue;
        }

        for (const auto &run : runs)
        {
            if (cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            if (run.periods.empty())
            {
                continue;
            }

            const auto startIt = std::lower_bound(anchors.begin(), anchors.end(), run.startSample);
            const auto endIt = std::upper_bound(startIt, anchors.end(), run.endSample);
            const size_t startIdx = static_cast<size_t>(startIt - anchors.begin());
            const size_t endIdx = static_cast<size_t>(endIt - anchors.begin());
            if (endIdx <= startIdx || (endIdx - startIdx) < kMinAnchorsPerWalkRun)
            {
                continue;
            }

            size_t cursorIdx = startIdx;

            while (cursorIdx + 1U < endIdx)
            {
                if (cancellationRequested(cancelRequested))
                {
                    return core::makeError(core::ErrorCode::OperationCancelled);
                }
                const int previous = anchors[cursorIdx];
                const double localPeriod = interpolateRunPeriod(run, previous);
                if (localPeriod <= 0.0)
                {
                    ++cursorIdx;
                    continue;
                }

                const int estimatedLength = static_cast<int>(std::llround(localPeriod));
                const double snapRatio = std::min(
                    core::constants::kDetectionWalkMaxHalfPeriodSnapRatio,
                    static_cast<double>(result.effectiveCycleLengthTolerance));
                const int snapTolerance = std::max(
                    core::constants::kDetectionWalkMinSnapToleranceSamples,
                    static_cast<int>(std::llround(localPeriod * snapRatio)));
                const auto nextIdx = findNearestAnchorIndex(
                    anchors, cursorIdx + 1U, endIdx, previous + estimatedLength, snapTolerance);

                const int length = nextIdx.has_value() ? anchors[*nextIdx] - previous : estimatedLength;
                if (length < config.minCycleLength || length > config.maxCycleLength)
                {
                    ++result.skippedPeriodsOutsideRangeCount;
                    ++cursorIdx;
                    continue;
                }
                if (!nextIdx.has_value())
                {
                    ++cursorIdx;
                    continue;
                }

                result.cycleSpans.push_back(detail::CycleSpan{previous, anchors[*nextIdx]});
                cursorIdx = *nextIdx;
            }
        }
    }

    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    return result;
}

}
