// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/pipeline_validation.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <vector>

#include "detection/detector_internal.h"
#include "dsp/analysis.h"

namespace david303ttl::wfcTTL::detection::pipeline {

namespace {

using core::Result;
using david303ttl::wfcTTL::detection::detail::CycleBuild;
using david303ttl::wfcTTL::detection::detail::CycleSpan;

constexpr size_t kRmsCancellationPollSamples = 65536U;

[[nodiscard]] Result<float> computeWindowRmsCancellable(
    const std::span<const float> samples, const std::function<bool()> &pollCancellation)
{
    if (samples.empty())
    {
        return core::constants::kZeroFloat;
    }

    double sumSquares = 0.0;
    for (size_t start = 0U; start < samples.size(); start += kRmsCancellationPollSamples)
    {
        if (pollCancellation())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto end = std::min(samples.size(), start + kRmsCancellationPollSamples);
        for (size_t index = start; index < end; ++index)
        {
            const auto sample = samples[index];
            sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
        }
    }

    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(samples.size())));
}

enum class RejectReason
{
    None,
    OutOfRange,
    LowRms,
    BoundaryOffset,
    SpectralError
};

struct CycleBuildRow
{
    bool valid{false};
    int start{0};
    int end{0};
    int length{0};
    float confidence{0.0f};
    float rms{0.0f};
    float estimatedF0Hz{0.0f};
    float oddEvenRatio{0.0f};
    FeatureVector feature{};
    std::optional<core::Error> error{std::nullopt};
    RejectReason rejectReason{RejectReason::None};
};

}

Result<PipelineCycleBuild> validateCycles(const std::span<const float> mono,
                                          const std::span<const CycleSpan> spans,
                                          const int sampleRate,
                                          const Config &config,
                                          ValidationDiagnostics *diagnostics,
                                          const std::function<bool()> &cancelRequested)
{
    std::atomic<bool> cancellationObserved{false};
    const auto pollCancellation = [&]() {
        if (cancellationObserved.load(std::memory_order_acquire))
        {
            return true;
        }
        if (cancelRequested && cancelRequested())
        {
            cancellationObserved.store(true, std::memory_order_release);
            return true;
        }
        return false;
    };

    if (pollCancellation())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    CycleBuild build;
    if (diagnostics != nullptr)
    {
        diagnostics->potentialCycleCount = 0;
        diagnostics->acceptedCycleCount = 0;
        diagnostics->rejectedOutOfRangeCount = 0;
        diagnostics->rejectedLowRmsCount = 0;
        diagnostics->rejectedBoundaryOffsetCount = 0;
        diagnostics->rejectedSpectralErrorCount = 0;
    }
    if (spans.empty())
    {
        return build;
    }

    const size_t rowCount = spans.size();
    if (diagnostics != nullptr)
    {
        diagnostics->potentialCycleCount = static_cast<int>(rowCount);
    }
    std::vector<CycleBuildRow> rows(rowCount);

    const auto evaluateRow = [&](const size_t index) {
        CycleBuildRow row{};
        if (pollCancellation())
        {
            row.error = core::makeError(core::ErrorCode::OperationCancelled);
            return row;
        }
        row.start = spans[index].startSample;
        row.end = spans[index].endSample;
        row.length = row.end - row.start;

        if (row.start < 0 || row.end > static_cast<int>(mono.size()) || row.length < config.minCycleLength ||
            row.length > config.maxCycleLength)
        {
            row.rejectReason = RejectReason::OutOfRange;
            return row;
        }

        const auto cycle = mono.subspan(static_cast<size_t>(row.start), static_cast<size_t>(row.length));
        const auto rms = computeWindowRmsCancellable(cycle, pollCancellation);
        if (!rms)
        {
            row.error = rms.error();
            return row;
        }
        row.rms = rms.value();
        if (row.rms < config.minCycleRms)
        {
            row.rejectReason = RejectReason::LowRms;
            return row;
        }

        if (pollCancellation())
        {
            row.error = core::makeError(core::ErrorCode::OperationCancelled);
            return row;
        }
        if (std::abs(mono[static_cast<size_t>(row.start)]) > config.maxBoundaryOffset)
        {
            row.rejectReason = RejectReason::BoundaryOffset;
            return row;
        }

        auto spectral = detail::analyzeCycleSpectrum(cycle, sampleRate);
        if (!spectral)
        {
            row.rejectReason = RejectReason::SpectralError;
            row.error = spectral.error();
            return row;
        }

        if (pollCancellation())
        {
            row.error = core::makeError(core::ErrorCode::OperationCancelled);
            return row;
        }
        row.estimatedF0Hz = detail::estimateCycleF0HzWithYin(cycle, sampleRate, config);
        if (pollCancellation())
        {
            row.error = core::makeError(core::ErrorCode::OperationCancelled);
            return row;
        }
        row.oddEvenRatio = dsp::computeOddEvenHarmonicRatio(cycle, row.estimatedF0Hz, sampleRate);
        row.confidence = detail::clampUnit(core::constants::kUnityFloat - std::abs(mono[static_cast<size_t>(row.start)]));

        row.feature.periodSamples = static_cast<float>(row.length);
        row.feature.rms = row.rms;
        row.feature.confidence = row.confidence;
        row.feature.spectralCentroidHz = spectral.value().centroidHz;
        row.feature.spectralFlatness = spectral.value().flatness;
        row.feature.spectralRolloffHz = spectral.value().rolloffHz;
        row.feature.estimatedF0Hz = row.estimatedF0Hz;
        row.feature.oddEvenRatio = row.oddEvenRatio;
        row.feature.spectralBandwidthHz = spectral.value().bandwidthHz;
        row.valid = true;
        return row;
    };

    detail::forEachIndexParallelUntil(rowCount, [&](const size_t index) {
        rows[index] = evaluateRow(index);
        return !cancellationObserved.load(std::memory_order_acquire);
    });

    if (cancellationObserved.load(std::memory_order_acquire) || pollCancellation())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    build.cycles.reserve(rowCount);
    build.features.reserve(rowCount);

    for (const auto &row : rows)
    {
        if (pollCancellation())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        if (row.error.has_value())
        {
            if (diagnostics != nullptr)
            {
                ++diagnostics->rejectedSpectralErrorCount;
            }
            return row.error.value();
        }
        if (!row.valid)
        {
            if (diagnostics != nullptr)
            {
                switch (row.rejectReason)
                {
                case RejectReason::OutOfRange:
                    ++diagnostics->rejectedOutOfRangeCount;
                    break;
                case RejectReason::LowRms:
                    ++diagnostics->rejectedLowRmsCount;
                    break;
                case RejectReason::BoundaryOffset:
                    ++diagnostics->rejectedBoundaryOffsetCount;
                    break;
                case RejectReason::SpectralError:
                    ++diagnostics->rejectedSpectralErrorCount;
                    break;
                case RejectReason::None:
                    break;
                }
            }
            continue;
        }
        build.cycles.push_back({static_cast<int>(build.cycles.size()), row.start, row.end, row.length,
                                row.confidence, row.rms, row.estimatedF0Hz, row.oddEvenRatio});
        build.features.push_back(row.feature);
        if (diagnostics != nullptr)
        {
            ++diagnostics->acceptedCycleCount;
        }
    }

    build.boundaries.reserve(build.cycles.size() * detail::kEdgesPerCycle);
    for (const auto &cycle : build.cycles)
    {
        if (pollCancellation())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        build.boundaries.push_back(cycle.startSample);
        build.boundaries.push_back(cycle.endSample);
    }
    std::sort(build.boundaries.begin(), build.boundaries.end());
    build.boundaries.erase(std::unique(build.boundaries.begin(), build.boundaries.end()),
                           build.boundaries.end());
    if (pollCancellation())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    return build;
}

}
