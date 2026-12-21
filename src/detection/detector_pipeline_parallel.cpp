// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detector_internal.h"
#include "detection/detection_method_adapters.h"
#include "detection/pipeline_consensus.h"

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace david303ttl::wfcTTL::detection::pipeline_stages {

namespace {

constexpr size_t kCenterSubframeOffsetDivisor = 2U;

struct FrameWorkItem
{
    size_t regionIndex{0U};
    size_t frameIndex{0U};
    detail::AnalysisFrame frame{};
};

[[nodiscard]] core::Result<FrameVotes> evaluateFrameMethods(
    const std::span<const float> frameSpan, const detail::AnalysisFrame &frameMeta,
    const int sampleRate, const Config &config,
    const std::array<const IDetectionMethod *, constants::kDefaultMethodCount> &orderedMethods,
    const std::function<bool()> &cancelRequested)
{
    FrameVotes votes{};
    votes.startSample = frameMeta.startSample;
    votes.endSample = frameMeta.endSample;
    votes.centerSample = frameMeta.centerSample;

    const DetectionMethodContext context{sampleRate, &config};
    for (size_t methodIdx = 0U; methodIdx < constants::kDefaultMethodCount; ++methodIdx)
    {
        if (cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto voteResult = orderedMethods[methodIdx]->estimatePeriod(frameSpan, context);
        if (!voteResult)
        {
            return voteResult.error();
        }
        votes.byMethod[methodIdx] = voteResult.value();
    }
    return votes;
}

[[nodiscard]] std::optional<size_t> methodSlotIndex(const std::string_view methodId) noexcept
{
    if (methodId == constants::kZeroCrossingMethodId)
    {
        return constants::kZeroCrossingMethodIndex;
    }
    if (methodId == constants::kAutocorrelationMethodId)
    {
        return constants::kAutocorrelationMethodIndex;
    }
    if (methodId == constants::kSpectralMethodId)
    {
        return constants::kSpectralMethodIndex;
    }
    return std::nullopt;
}

}

core::Result<std::vector<RegionFrameVotes>>
analyzeFrameVotes(const std::span<const float> analysisSpan,
                  const std::vector<AnalysisRegion> &activeRegions,
                  const Config &config, const int sampleRate,
                  const std::vector<std::unique_ptr<IDetectionMethod>> &methods,
                  const std::function<bool()> &cancelRequested)
{
    std::array<const IDetectionMethod *, constants::kDefaultMethodCount> orderedMethods{};
    for (const auto &method : methods)
    {
        if (!method)
        {
            return core::makeError(core::ErrorCode::InternalRuntimeError);
        }
        const auto slot = methodSlotIndex(method->id());
        if (!slot.has_value())
        {
            return core::makeError(core::ErrorCode::InternalRuntimeError);
        }
        orderedMethods[*slot] = method.get();
    }
    for (const auto *methodPtr : orderedMethods)
    {
        if (methodPtr == nullptr)
        {
            return core::makeError(core::ErrorCode::InternalRuntimeError);
        }
    }

    std::vector<RegionFrameVotes> regionVotes(activeRegions.size());
    std::vector<FrameWorkItem> workItems;

    for (size_t regionIdx = 0U; regionIdx < activeRegions.size(); ++regionIdx)
    {
        if (cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto &region = activeRegions[regionIdx];
        regionVotes[regionIdx].region = region;
        const auto grid = detail::buildFrameGrid(region.startSample, region.endSample, config);
        regionVotes[regionIdx].frames.resize(grid.size());
        for (size_t frameIdx = 0U; frameIdx < grid.size(); ++frameIdx)
        {
            if (frameIdx % 4096U == 0U && cancelRequested && cancelRequested())
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            workItems.push_back(FrameWorkItem{regionIdx, frameIdx, grid[frameIdx]});
        }
    }

    if (workItems.empty())
    {
        return regionVotes;
    }

    std::vector<core::Result<FrameVotes>> itemResults(
        workItems.size(), core::makeError(core::ErrorCode::InternalRuntimeError));
    std::atomic<bool> cancellationObserved{false};

    detail::forEachIndexParallelUntil(workItems.size(), [&](const size_t itemIndex) {
        if (cancellationObserved.load(std::memory_order_acquire))
        {
            return false;
        }
        if (cancelRequested && cancelRequested())
        {
            cancellationObserved.store(true, std::memory_order_release);
            itemResults[itemIndex] = core::makeError(core::ErrorCode::OperationCancelled);
            return false;
        }

        const auto &item = workItems[itemIndex];
        const auto start = static_cast<size_t>(item.frame.startSample);
        const auto length = static_cast<size_t>(item.frame.endSample - item.frame.startSample);
        const auto frameSpan = analysisSpan.subspan(start, length);

        auto fullVotes = evaluateFrameMethods(
            frameSpan, item.frame, sampleRate, config, orderedMethods, cancelRequested);
        if (!fullVotes)
        {
            itemResults[itemIndex] = fullVotes.error();
            if (fullVotes.error().code == core::ErrorCode::OperationCancelled)
            {
                cancellationObserved.store(true, std::memory_order_release);
                return false;
            }
            return true;
        }

        const auto localWindowSize = static_cast<size_t>(core::constants::kDetectionLocalSubframeSamples);
        if (frameSpan.size() > localWindowSize)
        {
            const auto subOffset = (frameSpan.size() - localWindowSize) / kCenterSubframeOffsetDivisor;
            const auto subSpan = frameSpan.subspan(subOffset, localWindowSize);
            Config localConfig = config;
            const int localMaxPeriod = std::min(
                config.maxCycleLength, core::constants::kDetectionLocalSubframeMaxPeriodSamples);
            localConfig.minCycleLength = std::min(config.minCycleLength, localMaxPeriod);
            localConfig.maxCycleLength = localMaxPeriod;

            auto localVotes =
                evaluateFrameMethods(subSpan, item.frame, sampleRate, localConfig, orderedMethods,
                                     cancelRequested);
            if (!localVotes)
            {
                itemResults[itemIndex] = localVotes.error();
                if (localVotes.error().code == core::ErrorCode::OperationCancelled)
                {
                    cancellationObserved.store(true, std::memory_order_release);
                    return false;
                }
                return true;
            }

            const auto fullEval = pipeline::evaluateFrameConsensus(fullVotes.value(), config);
            const auto localEval = pipeline::evaluateFrameConsensus(localVotes.value(), localConfig);
            const float minPeriod = static_cast<float>(core::constants::kDetectionMinPeriodSamples);
            if (localEval.hasValidAcRef && localEval.medianPeriod >= minPeriod &&
                (!fullEval.hasValidAcRef || localEval.score >= fullEval.score))
            {
                itemResults[itemIndex] = localVotes.value();
                return true;
            }
        }

        itemResults[itemIndex] = fullVotes.value();
        return true;
    });

    if (cancellationObserved.load(std::memory_order_acquire))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    for (size_t itemIndex = 0U; itemIndex < workItems.size(); ++itemIndex)
    {
        if (!itemResults[itemIndex])
        {
            return itemResults[itemIndex].error();
        }
        const auto &item = workItems[itemIndex];
        regionVotes[item.regionIndex].frames[item.frameIndex] = itemResults[itemIndex].value();
    }

    return regionVotes;
}

}
