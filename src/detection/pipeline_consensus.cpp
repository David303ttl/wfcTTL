// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/pipeline_consensus.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "core/constants.h"
#include "detection/detector_internal.h"

namespace david303ttl::wfcTTL::detection::pipeline {

namespace {

constexpr double kWeightedMedianTieEpsilon = 1.0e-9;
constexpr size_t kMinAgreeingMethodsForSpread = 2U;
constexpr int kSingleAgreeingMethodCount = 1;
constexpr int kTwoAgreeingMethodsCount = 2;
constexpr int kAllAgreeingMethodsCount = 3;
constexpr int kRunBoundaryMidpointDivisor = 2;

[[nodiscard]] bool cancellationRequested(const std::function<bool()> &cancelRequested)
{
    return cancelRequested && cancelRequested();
}

struct WeightedPeriodSample
{
    size_t methodIndex{0U};
    float periodSamples{0.0f};
    double voteWeight{0.0};
};

[[nodiscard]] float resolveMethodPeriodToFundamental(const float votedPeriod, const float referencePeriod,
                                                     const float tolerance, const float minPeriod,
                                                     const float maxPeriod) noexcept
{
    int bestFactor = 1;
    double bestRelError = std::numeric_limits<double>::max();
    const double ref = static_cast<double>(referencePeriod);
    for (int factor = 1; factor <= core::constants::kDetectionConsensusMaxSubmultipleFactor; ++factor)
    {
        const double scaled = static_cast<double>(factor) * static_cast<double>(votedPeriod);
        const double relError = std::abs(scaled - ref) / ref;
        if (relError < bestRelError)
        {
            bestRelError = relError;
            bestFactor = factor;
        }
    }

    if (bestRelError <= static_cast<double>(tolerance))
    {
        return std::clamp(static_cast<float>(bestFactor) * votedPeriod, minPeriod, maxPeriod);
    }
    return votedPeriod;
}

[[nodiscard]] float computeWeightedMedianPeriod(std::vector<WeightedPeriodSample> samples) noexcept
{
    if (samples.empty())
    {
        return core::constants::kZeroFloat;
    }

    std::sort(samples.begin(), samples.end(),
              [](const WeightedPeriodSample &lhs, const WeightedPeriodSample &rhs) {
                  if (lhs.periodSamples != rhs.periodSamples)
                  {
                      return lhs.periodSamples < rhs.periodSamples;
                  }
                  return lhs.methodIndex < rhs.methodIndex;
              });

    double totalWeight = 0.0;
    for (const auto &sample : samples)
    {
        totalWeight += sample.voteWeight;
    }
    if (totalWeight <= static_cast<double>(core::constants::kEpsilon))
    {
        return core::constants::kZeroFloat;
    }

    const double halfWeight = static_cast<double>(detail::kMedianInterpolationWeight) * totalWeight;
    double cumulative = 0.0;
    for (size_t index = 0U; index < samples.size(); ++index)
    {
        cumulative += samples[index].voteWeight;
        if (cumulative + kWeightedMedianTieEpsilon >= halfWeight)
        {
            if (std::abs(cumulative - halfWeight) <= kWeightedMedianTieEpsilon &&
                index + 1U < samples.size())
            {
                return detail::kMedianInterpolationWeight *
                       (samples[index].periodSamples + samples[index + 1U].periodSamples);
            }
            return samples[index].periodSamples;
        }
    }

    return samples.back().periodSamples;
}

struct EvaluatedFrame
{
    bool voiced{false};
    detail::LocalPeriod localPeriod{};
};

[[nodiscard]] bool hasAbruptPeriodJump(const float previousPeriod, const float currentPeriod) noexcept
{
    const float maxPeriod = std::max(previousPeriod, currentPeriod);
    if (maxPeriod <= core::constants::kZeroFloat)
    {
        return false;
    }
    const float relDiff = std::abs(currentPeriod - previousPeriod) / maxPeriod;
    return relDiff > core::constants::kDetectionAbruptPeriodJumpRatio;
}

[[nodiscard]] int computeRunStartSample(const detail::RegionFrameVotes &region,
                                        const size_t firstFrameIdx) noexcept
{
    if (firstFrameIdx == 0U)
    {
        return region.frames[0U].startSample;
    }
    return (region.frames[firstFrameIdx - 1U].centerSample + region.frames[firstFrameIdx].centerSample) /
           kRunBoundaryMidpointDivisor;
}

[[nodiscard]] int computeRunEndSample(const detail::RegionFrameVotes &region,
                                      const size_t lastFrameIdx) noexcept
{
    if (lastFrameIdx + 1U >= region.frames.size())
    {
        return region.frames.back().endSample;
    }
    return (region.frames[lastFrameIdx].centerSample + region.frames[lastFrameIdx + 1U].centerSample) /
           kRunBoundaryMidpointDivisor;
}

}

std::array<float, constants::kDefaultMethodCount> enabledMethodWeights(const Config &config) noexcept
{
    return {core::constants::kConsensusWeightZeroCrossing,
            core::constants::kConsensusWeightAutocorrelation,
            config.enableSpectral ? core::constants::kConsensusWeightSpectral : core::constants::kZeroFloat};
}

FrameConsensusEvaluation evaluateFrameConsensus(const detail::FrameVotes &frame, const Config &config)
{
    FrameConsensusEvaluation evaluation;

    const auto weights = enabledMethodWeights(config);
    double totalEnabledWeight = 0.0;
    for (const float weight : weights)
    {
        totalEnabledWeight += static_cast<double>(weight);
    }

    const float minAllowedPeriod = static_cast<float>(core::constants::kDetectionMinPeriodSamples);
    const float maxAllowedPeriod = static_cast<float>(config.maxCycleLength);

    const auto &acVote = frame.byMethod[constants::kAutocorrelationMethodIndex];
    evaluation.hasValidAcRef =
        acVote.has_value() &&
        acVote->confidence >= core::constants::kDetectionMinAutocorrelation &&
        acVote->periodSamples >= minAllowedPeriod &&
        acVote->periodSamples <= maxAllowedPeriod;

    std::array<float, constants::kDefaultMethodCount> resolvedPeriods{};
    std::array<bool, constants::kDefaultMethodCount> hasEnabledVote{};
    std::vector<WeightedPeriodSample> weightedSamples;
    weightedSamples.reserve(constants::kDefaultMethodCount);

    for (size_t methodIdx = 0U; methodIdx < constants::kDefaultMethodCount; ++methodIdx)
    {
        const float methodWeight = weights[methodIdx];
        const auto &vote = frame.byMethod[methodIdx];
        if (methodWeight <= core::constants::kZeroFloat || !vote.has_value() ||
            vote->periodSamples <= core::constants::kZeroFloat || vote->confidence <= core::constants::kZeroFloat)
        {
            continue;
        }

        float resolvedPeriod = vote->periodSamples;
        if (evaluation.hasValidAcRef && methodIdx != constants::kAutocorrelationMethodIndex)
        {
            resolvedPeriod = resolveMethodPeriodToFundamental(
                vote->periodSamples, acVote->periodSamples, config.cycleLengthTolerance,
                minAllowedPeriod, maxAllowedPeriod);
        }
        resolvedPeriods[methodIdx] = resolvedPeriod;
        hasEnabledVote[methodIdx] = true;

        const double effectiveWeight =
            static_cast<double>(methodWeight) *
            static_cast<double>(detail::clampUnit(vote->confidence));
        if (effectiveWeight > static_cast<double>(core::constants::kEpsilon))
        {
            weightedSamples.push_back(WeightedPeriodSample{methodIdx, resolvedPeriod, effectiveWeight});
        }
    }

    evaluation.medianPeriod = computeWeightedMedianPeriod(std::move(weightedSamples));
    double agreeingScoreSum = 0.0;
    float agreeingMinPeriod = std::numeric_limits<float>::max();
    float agreeingMaxPeriod = std::numeric_limits<float>::lowest();

    if (evaluation.medianPeriod > core::constants::kZeroFloat)
    {
        const float allowedSpread = evaluation.medianPeriod * config.cycleLengthTolerance;
        for (size_t methodIdx = 0U; methodIdx < constants::kDefaultMethodCount; ++methodIdx)
        {
            if (!hasEnabledVote[methodIdx])
            {
                continue;
            }
            if (std::abs(resolvedPeriods[methodIdx] - evaluation.medianPeriod) <= allowedSpread)
            {
                evaluation.agrees[methodIdx] = true;
                ++evaluation.agreeingCount;
                agreeingMinPeriod = std::min(agreeingMinPeriod, resolvedPeriods[methodIdx]);
                agreeingMaxPeriod = std::max(agreeingMaxPeriod, resolvedPeriods[methodIdx]);
                agreeingScoreSum +=
                    static_cast<double>(weights[methodIdx]) *
                    static_cast<double>(detail::clampUnit(frame.byMethod[methodIdx]->confidence));
            }
        }
    }

    if (static_cast<size_t>(evaluation.agreeingCount) >= kMinAgreeingMethodsForSpread)
    {
        evaluation.periodSpreadSamples = agreeingMaxPeriod - agreeingMinPeriod;
    }

    evaluation.score =
        totalEnabledWeight > static_cast<double>(core::constants::kEpsilon)
            ? detail::clampUnit(static_cast<float>(agreeingScoreSum / totalEnabledWeight))
            : core::constants::kZeroFloat;
    return evaluation;
}

core::Result<detail::ConsensusResult> buildPeriodConsensus(
    const std::vector<detail::RegionFrameVotes> &regionFrames, const Config &config,
    const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    detail::ConsensusResult result;
    result.runsByRegion.resize(regionFrames.size());

    const float minAllowedPeriod = static_cast<float>(core::constants::kDetectionMinPeriodSamples);
    const float maxAllowedPeriod = static_cast<float>(config.maxCycleLength);

    std::array<std::vector<float>, constants::kDefaultMethodCount> methodPeriods{};
    std::array<double, constants::kDefaultMethodCount> methodConfidenceSums{};
    double spreadSum = 0.0;
    int spreadFrameCount = 0;

    for (size_t regionIdx = 0U; regionIdx < regionFrames.size(); ++regionIdx)
    {
        const auto &region = regionFrames[regionIdx];
        std::vector<EvaluatedFrame> evaluatedFrames(region.frames.size());

        for (size_t frameIdx = 0U; frameIdx < region.frames.size(); ++frameIdx)
        {
            if (cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            const auto &frame = region.frames[frameIdx];
            ++result.telemetry.totalFrameCount;

            for (size_t methodIdx = 0U; methodIdx < constants::kDefaultMethodCount; ++methodIdx)
            {
                const auto &vote = frame.byMethod[methodIdx];
                if (!vote.has_value())
                {
                    continue;
                }
                ++result.telemetry.methodVoteCounts[methodIdx];
                methodPeriods[methodIdx].push_back(vote->periodSamples);
                methodConfidenceSums[methodIdx] += static_cast<double>(detail::clampUnit(vote->confidence));
            }

            const auto evaluation = evaluateFrameConsensus(frame, config);

            if (evaluation.agreeingCount == kSingleAgreeingMethodCount)
            {
                result.telemetry.disagreement.zcOnlyCount +=
                    static_cast<int>(evaluation.agrees[constants::kZeroCrossingMethodIndex]);
                result.telemetry.disagreement.acOnlyCount +=
                    static_cast<int>(evaluation.agrees[constants::kAutocorrelationMethodIndex]);
                result.telemetry.disagreement.spectralOnlyCount +=
                    static_cast<int>(evaluation.agrees[constants::kSpectralMethodIndex]);
            }
            else if (evaluation.agreeingCount == kTwoAgreeingMethodsCount)
            {
                ++result.telemetry.disagreement.overlapAnyTwoCount;
            }
            else if (evaluation.agreeingCount == kAllAgreeingMethodsCount)
            {
                ++result.telemetry.disagreement.overlapAllCount;
            }

            if (static_cast<size_t>(evaluation.agreeingCount) >= kMinAgreeingMethodsForSpread)
            {
                spreadSum += static_cast<double>(evaluation.periodSpreadSamples);
                ++spreadFrameCount;
            }

            const bool isVoiced = evaluation.hasValidAcRef &&
                                  evaluation.medianPeriod >= minAllowedPeriod &&
                                  evaluation.medianPeriod <= maxAllowedPeriod &&
                                  evaluation.score >= config.consensusThreshold;
            if (isVoiced)
            {
                ++result.telemetry.voicedFrameCount;
                evaluatedFrames[frameIdx] = EvaluatedFrame{
                    true, detail::LocalPeriod{frame.centerSample, evaluation.medianPeriod, evaluation.score}};
            }
        }

        auto &regionRuns = result.runsByRegion[regionIdx];
        size_t index = 0U;
        while (index < evaluatedFrames.size())
        {
            if (cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            if (!evaluatedFrames[index].voiced)
            {
                ++index;
                continue;
            }

            detail::VoicedRun run;
            run.periods.push_back(evaluatedFrames[index].localPeriod);

            size_t nextIdx = index + 1U;
            while (nextIdx < evaluatedFrames.size() && evaluatedFrames[nextIdx].voiced)
            {
                if (cancellationRequested(cancelRequested))
                {
                    return core::makeError(core::ErrorCode::OperationCancelled);
                }
                if (hasAbruptPeriodJump(run.periods.back().periodSamples,
                                        evaluatedFrames[nextIdx].localPeriod.periodSamples))
                {
                    break;
                }
                run.periods.push_back(evaluatedFrames[nextIdx].localPeriod);
                ++nextIdx;
            }

            const size_t runEndIdx = nextIdx - 1U;
            run.startSample = computeRunStartSample(region, index);
            run.endSample = computeRunEndSample(region, runEndIdx);
            regionRuns.push_back(std::move(run));

            index = nextIdx;
        }
    }

    for (size_t methodIdx = 0U; methodIdx < constants::kDefaultMethodCount; ++methodIdx)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const int voteCount = result.telemetry.methodVoteCounts[methodIdx];
        result.telemetry.methodAverageConfidences[methodIdx] =
            voteCount > 0
                ? detail::clampUnit(static_cast<float>(methodConfidenceSums[methodIdx] /
                                                       static_cast<double>(voteCount)))
                : core::constants::kZeroFloat;
        result.telemetry.methodMedianPeriods[methodIdx] =
            voteCount > 0 ? static_cast<int>(std::lround(detail::medianOf(methodPeriods[methodIdx]))) : 0;

        if (methodIdx == constants::kAutocorrelationMethodIndex)
        {
            result.telemetry.methodDegraded[methodIdx] =
                voteCount == 0 ||
                result.telemetry.methodAverageConfidences[methodIdx] < core::constants::kDetectionMinAutocorrelation;
        }
        else
        {
            result.telemetry.methodDegraded[methodIdx] = voteCount == 0;
        }
    }

    result.telemetry.disagreement.meanBoundarySpreadSamples =
        spreadFrameCount > 0 ? static_cast<float>(spreadSum / static_cast<double>(spreadFrameCount))
                             : core::constants::kZeroFloat;

    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    return result;
}

}
