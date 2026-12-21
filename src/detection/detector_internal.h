// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_DETECTOR_INTERNAL_H
#define DAVID303TTL_WFCTTL_DETECTION_DETECTOR_INTERNAL_H

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <future>
#include <span>
#include <thread>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "core/numeric_utils.h"
#include "detection/detector.h"
#include "detection/detector_pipeline_stages.h"
#include "dsp/analysis.h"
#include "dsp/fft.h"
#include "dsp/primitives.h"
#include "dsp/work_buffer.h"

namespace david303ttl::wfcTTL::detection::detail {

using pipeline_stages::AnalysisFrame;
using pipeline_stages::AnalysisRegion;
using pipeline_stages::BoundaryWalkResult;
using pipeline_stages::ConsensusResult;
using pipeline_stages::CycleBuild;
using pipeline_stages::CycleSpan;
using pipeline_stages::DetectionPreparation;
using pipeline_stages::FrameConsensusDiagnostics;
using pipeline_stages::FrameVotes;
using pipeline_stages::LocalPeriod;
using pipeline_stages::RegionFrameVotes;
using pipeline_stages::VoicedRun;

inline constexpr float kMedianInterpolationWeight = 0.5f;
inline constexpr size_t kMedianMidpointDivisor = 2U;
inline constexpr size_t kSingleWorkerCount = 1U;
inline constexpr size_t kHalfSpectrumDivisor = core::constants::kHalfSpectrumDivisor;
inline constexpr size_t kEdgesPerCycle = 2U;
inline constexpr int kFrameCenterDivisor = 2;

[[nodiscard]] inline std::atomic<bool> &detectorParallelState() noexcept
{
    static std::atomic<bool> parallel{true};
    return parallel;
}

[[nodiscard]] inline bool detectorParallelEnabled() noexcept
{
    return detectorParallelState().load(std::memory_order_acquire);
}

class ScopedDetectorParallelOverride
{
  public:
    explicit ScopedDetectorParallelOverride(const bool enabled) noexcept
        : previous_(detectorParallelState().exchange(enabled, std::memory_order_acq_rel))
    {
    }

    ~ScopedDetectorParallelOverride() { detectorParallelState().store(previous_, std::memory_order_release); }

    ScopedDetectorParallelOverride(const ScopedDetectorParallelOverride &) = delete;
    ScopedDetectorParallelOverride &operator=(const ScopedDetectorParallelOverride &) = delete;

  private:
    bool previous_;
};

template <typename IndexFn>
void forEachIndexParallelUntil(const size_t count, IndexFn &&fn)
{
    if (count == 0U)
    {
        return;
    }

    const size_t maxWorkers =
        detectorParallelEnabled()
            ? std::max<size_t>(kSingleWorkerCount, static_cast<size_t>(std::thread::hardware_concurrency()))
            : kSingleWorkerCount;
    const size_t workerCount = std::min(maxWorkers, count);
    std::atomic<bool> stop{false};
    if (workerCount <= kSingleWorkerCount)
    {
        for (size_t index = 0U; index < count && !stop.load(std::memory_order_acquire); ++index)
        {
            if (!fn(index))
            {
                stop.store(true, std::memory_order_release);
            }
        }
        return;
    }

    std::vector<std::future<void>> workers;
    workers.reserve(workerCount);
    for (size_t worker = 0U; worker < workerCount; ++worker)
    {
        workers.push_back(std::async(std::launch::async, [worker, workerCount, count, &fn, &stop]() {
            for (size_t index = worker;
                 index < count && !stop.load(std::memory_order_acquire); index += workerCount)
            {
                if (!fn(index))
                {
                    stop.store(true, std::memory_order_release);
                }
            }
        }));
    }
    for (auto &worker : workers)
    {
        worker.get();
    }
}

[[nodiscard]] inline float clampUnit(const float value) noexcept
{
    return std::clamp(value, core::constants::kZeroFloat, core::constants::kUnityFloat);
}

template <typename ResultT = float, typename T>
[[nodiscard]] inline ResultT medianOf(std::vector<T> values) noexcept
{
    if (values.empty())
    {
        return static_cast<ResultT>(core::constants::kZeroFloat);
    }

    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / kMedianMidpointDivisor);
    std::nth_element(values.begin(), middle, values.end());
    if ((values.size() & 1U) != 0U)
    {
        return static_cast<ResultT>(*middle);
    }

    const auto lowerMiddle = middle - 1;
    std::nth_element(values.begin(), lowerMiddle, values.end());
    return static_cast<ResultT>(kMedianInterpolationWeight) *
           (static_cast<ResultT>(*lowerMiddle) + static_cast<ResultT>(*middle));
}

[[nodiscard]] inline float computeWindowRms(const std::span<const float> mono) noexcept
{
    if (mono.empty())
    {
        return core::constants::kZeroFloat;
    }

    double sumSquares = 0.0;
    for (const auto sample : mono)
    {
        sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(mono.size())));
}

[[nodiscard]] inline core::Result<std::vector<float>> prepareMono(
    const core::AudioBuffer &input, const std::function<bool()> &cancelRequested = {})
{
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    const auto rms = input.monoRms(cancelRequested);
    if (!rms)
    {
        return rms.error();
    }

    auto mono = input.getMono(cancelRequested);
    if (!mono)
    {
        return mono.error();
    }

    dsp::WorkBuffer workBuffer;
    const auto dispatch = dsp::makeDispatch(true);
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    const auto centered = dsp::removeDcOffset(mono.value(), workBuffer, dispatch);
    if (!centered)
    {
        return centered.error();
    }

    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    return centered.value();
}

[[nodiscard]] inline core::Result<dsp::SpectralFeatures>
analyzeCycleSpectrum(const std::span<const float> cycle, const int sampleRate)
{
    const auto fftSize = core::nextPowerOfTwo(std::clamp<size_t>(
        cycle.size(), core::constants::kDetectionMinAnalysisFftSize, core::constants::kDefaultFftSize));
    const auto analyzer = dsp::SpectralAnalyzer::cached(static_cast<size_t>(fftSize), sampleRate);
    if (!analyzer)
    {
        return analyzer.error();
    }

    thread_local std::vector<float> frame;
    frame.assign(static_cast<size_t>(fftSize), core::constants::kZeroFloat);
    const auto copyLength = std::min(cycle.size(), frame.size());
    std::copy_n(cycle.begin(), static_cast<std::ptrdiff_t>(copyLength), frame.begin());

    thread_local dsp::WorkBuffer workBuffer;
    return analyzer.value()->analyze(frame, workBuffer);
}

inline void fillYinAnalysisFrame(const std::span<const float> cycle, std::vector<float> &expanded)
{
    if (cycle.empty())
    {
        expanded.clear();
        return;
    }

    const auto minimumSize = std::max(core::constants::kYinMinAnalysisSamples,
                                      static_cast<int>(cycle.size()) * core::constants::kYinMinRepeatedPeriods);
    expanded.resize(static_cast<size_t>(minimumSize));
    for (size_t index = 0; index < expanded.size(); ++index)
    {
        expanded[index] = cycle[index % cycle.size()];
    }
}

[[nodiscard]] inline float estimateCycleF0HzWithYin(const std::span<const float> cycle, const int sampleRate,
                                                    const Config &config)
{
    thread_local std::vector<float> analysis;
    fillYinAnalysisFrame(cycle, analysis);
    const auto yin = dsp::estimateFundamentalYin(analysis, sampleRate, config.minCycleLength,
                                                 config.maxCycleLength, core::constants::kYinThreshold,
                                                 core::constants::kYinConfidenceFloor);
    if (!yin.valid)
    {
        return core::constants::kZeroFloat;
    }
    return yin.f0Hz;
}

[[nodiscard]] inline dsp::ZeroCrossingDirection toDirection(const ZeroCrossingMode mode) noexcept
{
    if (mode == ZeroCrossingMode::Pos)
    {
        return dsp::ZeroCrossingDirection::Positive;
    }
    if (mode == ZeroCrossingMode::Neg)
    {
        return dsp::ZeroCrossingDirection::Negative;
    }
    return dsp::ZeroCrossingDirection::Both;
}

[[nodiscard]] inline std::vector<int> collectCycleBoundaryEdges(const std::span<const Cycle> cycles)
{
    std::vector<int> edges;
    edges.reserve(cycles.size() * kEdgesPerCycle);
    for (const auto &cycle : cycles)
    {
        edges.push_back(cycle.startSample);
        edges.push_back(cycle.endSample);
    }
    std::sort(edges.begin(), edges.end());
    edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
    return edges;
}

[[nodiscard]] core::Result<double> refineZeroCrossingPosition(
    std::span<const float> signal, int crossingIndex, int searchFloor,
    dsp::ZeroCrossingDirection direction, const std::function<bool()> &cancelRequested = {});

[[nodiscard]] core::Result<std::vector<int>>
findConfiguredZeroCrossings(std::span<const float> mono, const Config &config,
                            const std::function<bool()> &cancelRequested = {});

[[nodiscard]] int computeAnalysisFrameLength(const Config &config) noexcept;
[[nodiscard]] int computeAnalysisHopSamples(int frameLength) noexcept;
[[nodiscard]] std::vector<AnalysisFrame> buildFrameGrid(int regionStart, int regionEnd,
                                                        const Config &config);

void applyModeSpecificOutputs(DetectionResult &result, const Config &config);
[[nodiscard]] std::vector<ScwRegion> buildRegions(const std::vector<Cycle> &cycles,
                                                  const Config &config) noexcept;
void populateTelemetry(DetectionResult &result, const FrameConsensusDiagnostics &consensus,
                       const Config &config, int analysisRegionCount, float effectiveCycleLengthTolerance,
                       bool usedAdaptiveTolerance) noexcept;

}

#endif
