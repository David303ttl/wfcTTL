// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detector_internal.h"

#include <algorithm>
#include <cmath>

namespace david303ttl::wfcTTL::detection::pipeline_stages {

namespace {

constexpr int kUnsetSampleIndex = -1;
constexpr int kMinimumLocalMeanRadius = 1;
constexpr size_t kRegionHalfDivisor = 2U;
constexpr size_t kCancellationPollSamples = 65536U;

[[nodiscard]] bool cancellationRequested(const std::function<bool()> &cancelRequested)
{
    return cancelRequested && cancelRequested();
}

[[nodiscard]] core::Result<float> computeWindowRms(
    const std::span<const float> mono, const std::function<bool()> &cancelRequested)
{
    if (mono.empty())
    {
        return core::constants::kZeroFloat;
    }

    double sumSquares = 0.0;
    for (size_t start = 0U; start < mono.size(); start += kCancellationPollSamples)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }

        const auto end = std::min(mono.size(), start + kCancellationPollSamples);
        for (size_t index = start; index < end; ++index)
        {
            const auto sample = mono[index];
            sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
        }
    }
    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(mono.size())));
}

[[nodiscard]] core::Result<std::vector<float>> locallyDetrendIfNeeded(
    const std::span<const float> mono, const Config &config,
    const std::function<bool()> &cancelRequested)
{
    std::vector<float> detrended(mono.size());
    if (detrended.empty())
    {
        return detrended;
    }

    for (size_t start = 0U; start < mono.size(); start += kCancellationPollSamples)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto end = std::min(mono.size(), start + kCancellationPollSamples);
        std::copy(mono.begin() + static_cast<std::ptrdiff_t>(start),
                  mono.begin() + static_cast<std::ptrdiff_t>(end),
                  detrended.begin() + static_cast<std::ptrdiff_t>(start));
    }

    const auto midpoint = detrended.size() / kRegionHalfDivisor;
    double leftMean = 0.0;
    double rightMean = 0.0;
    for (size_t index = 0U; index < midpoint; ++index)
    {
        if (index % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        leftMean += detrended[index];
    }
    for (size_t index = midpoint; index < detrended.size(); ++index)
    {
        if ((index - midpoint) % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        rightMean += detrended[index];
    }
    leftMean = midpoint > 0U ? leftMean / static_cast<double>(midpoint) : 0.0;
    rightMean = (detrended.size() - midpoint) > 0U
                    ? rightMean / static_cast<double>(detrended.size() - midpoint)
                    : 0.0;

    const auto rms = computeWindowRms(mono, cancelRequested);
    if (!rms)
    {
        return rms.error();
    }
    if (rms.value() <= core::constants::kEpsilon)
    {
        return detrended;
    }

    const auto meanDriftRatio =
        static_cast<float>(std::abs(rightMean - leftMean) / static_cast<double>(rms.value()));
    if (meanDriftRatio < core::constants::kDetectionLocalDetrendMeanDriftRatio)
    {
        return detrended;
    }

    const auto window =
        std::max(config.minCycleLength, core::constants::kDetectionMinActiveRegionSamples);
    std::vector<double> prefix(detrended.size() + 1U, 0.0);
    for (size_t index = 0U; index < detrended.size(); ++index)
    {
        if (index % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        prefix[index + 1U] = prefix[index] + static_cast<double>(detrended[index]);
    }

    const auto halfWindow = std::max(kMinimumLocalMeanRadius, window / static_cast<int>(kRegionHalfDivisor));
    for (size_t index = 0U; index < detrended.size(); ++index)
    {
        if (index % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto begin = static_cast<size_t>(std::max(0, static_cast<int>(index) - halfWindow));
        const auto end = static_cast<size_t>(
            std::min(static_cast<int>(detrended.size()), static_cast<int>(index) + halfWindow));
        const auto count = std::max<size_t>(1U, end - begin);
        const auto localMean =
            static_cast<float>((prefix[end] - prefix[begin]) / static_cast<double>(count));
        detrended[index] -= localMean;
    }
    return detrended;
}

[[nodiscard]] core::Result<std::vector<AnalysisRegion>> splitOnExtendedSilence(
    const std::span<const float> mono, const Config &config,
    const std::function<bool()> &cancelRequested)
{
    std::vector<AnalysisRegion> regions;
    if (mono.empty())
    {
        return regions;
    }

    const auto silenceThreshold = std::max(
        core::constants::kMinInputRms, config.minCycleRms * core::constants::kDetectionSilenceThresholdRatio);
    const auto minimumSilenceGap =
        std::max(config.maxCycleLength, core::constants::kDetectionSilenceSplitMinSamples);
    const auto minimumRegionLength =
        std::max(config.minCycleLength, core::constants::kDetectionMinActiveRegionSamples);

    int activeStart = kUnsetSampleIndex;
    int silenceStart = kUnsetSampleIndex;
    for (int index = 0; index < static_cast<int>(mono.size()); ++index)
    {
        if (static_cast<size_t>(index) % kCancellationPollSamples == 0U &&
            cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto active = std::abs(mono[static_cast<size_t>(index)]) > silenceThreshold;
        if (active)
        {
            if (activeStart < core::constants::kZeroCount)
            {
                activeStart = index;
            }
            silenceStart = kUnsetSampleIndex;
            continue;
        }

        if (activeStart < core::constants::kZeroCount)
        {
            continue;
        }
        if (silenceStart < core::constants::kZeroCount)
        {
            silenceStart = index;
        }

        if (index - silenceStart + 1 >= minimumSilenceGap)
        {
            const auto regionEnd = silenceStart;
            if (regionEnd - activeStart >= minimumRegionLength)
            {
                regions.push_back({activeStart, regionEnd});
            }
            activeStart = kUnsetSampleIndex;
            silenceStart = kUnsetSampleIndex;
        }
    }

    if (activeStart >= core::constants::kZeroCount)
    {
        const auto regionEnd = static_cast<int>(mono.size());
        if (regionEnd - activeStart >= minimumRegionLength)
        {
            regions.push_back({activeStart, regionEnd});
        }
    }

    return regions;
}

}

core::Result<DetectionPreparation> prepareDetection(
    const std::span<const float> mono, const Config &config,
    const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    DetectionPreparation preparation;
    auto detrended = locallyDetrendIfNeeded(mono, config, cancelRequested);
    if (!detrended)
    {
        return detrended.error();
    }
    preparation.analysisSignal = std::move(detrended.value());
    const auto analysisSpan =
        std::span<const float>(preparation.analysisSignal.data(), preparation.analysisSignal.size());
    auto activeRegions = splitOnExtendedSilence(analysisSpan, config, cancelRequested);
    if (!activeRegions)
    {
        return activeRegions.error();
    }
    preparation.activeRegions = std::move(activeRegions.value());
    return preparation;
}

}
