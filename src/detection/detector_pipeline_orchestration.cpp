// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detector_internal.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <vector>

#include "detection/pipeline_consensus.h"
#include "detection/pipeline_refinement.h"
#include "detection/pipeline_validation.h"
#include "dsp/analysis.h"
#include "dsp/loop_conditioning.h"

namespace david303ttl::wfcTTL::detection::pipeline_stages {

core::Result<CycleBuild> runValidationStage(const std::span<const float> mono,
                                              const std::span<const CycleSpan> spans,
                                              const int sampleRate, const Config &config,
                                              ValidationDiagnostics *diagnostics,
                                              const std::function<bool()> &cancelRequested)
{
    return pipeline::validateCycles(mono, spans, sampleRate, config, diagnostics, cancelRequested);
}

}

namespace david303ttl::wfcTTL::detection {

namespace {

[[nodiscard]] core::Result<std::vector<std::vector<int>>>
collectAnchorsByRegion(const std::span<const float> analysisSpan,
                       const std::vector<pipeline_stages::AnalysisRegion> &regions,
                       const Config &config,
                       const std::function<bool()> &cancelRequested)
{
    constexpr size_t kCancellationPollEntries = 4096U;
    std::vector<std::vector<int>> anchorsByRegion(regions.size());
    for (size_t regionIdx = 0U; regionIdx < regions.size(); ++regionIdx)
    {
        if (cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto &region = regions[regionIdx];
        const auto regionSpan = analysisSpan.subspan(
            static_cast<size_t>(region.startSample),
            static_cast<size_t>(region.endSample - region.startSample));
        auto anchors = detail::findConfiguredZeroCrossings(regionSpan, config, cancelRequested);
        if (!anchors)
        {
            return anchors.error();
        }
        for (size_t anchorIdx = 0U; anchorIdx < anchors.value().size(); ++anchorIdx)
        {
            if (anchorIdx % kCancellationPollEntries == 0U && cancelRequested && cancelRequested())
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            anchors.value()[anchorIdx] += region.startSample;
        }
        anchorsByRegion[regionIdx] = std::move(anchors.value());
    }
    return anchorsByRegion;
}

[[nodiscard]] core::Result<DetectionResult>
assembleDetectionResult(const Mode mode, const Config &config, pipeline_stages::CycleBuild &&build)
{
    DetectionResult result;
    result.mode = mode;
    result.boundaries = std::move(build.boundaries);
    result.cycles = std::move(build.cycles);
    result.featureMatrix = std::move(build.features);

    if (static_cast<int>(result.cycles.size()) < core::constants::kMinValidCyclesForExport)
    {
        return core::makeError(core::ErrorCode::NotEnoughCyclesAfterDetection);
    }

    detail::applyModeSpecificOutputs(result, config);
    return result;
}

}

core::Result<DetectionResult> Detector::run(const core::AudioBuffer &input, const Mode mode, Config config,
                                            ValidationDiagnostics *diagnostics,
                                            const std::function<bool()> &cancelRequested) const
{
    if (diagnostics != nullptr)
    {
        *diagnostics = {};
    }

    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    const auto mono = detail::prepareMono(input, cancelRequested);
    if (!mono)
    {
        return mono.error();
    }

    const auto preparationResult = pipeline_stages::prepareDetection(mono.value(), config, cancelRequested);
    if (!preparationResult)
    {
        return preparationResult.error();
    }
    const auto &preparation = preparationResult.value();
    if (diagnostics != nullptr)
    {
        diagnostics->analysisRegionCount = static_cast<int>(preparation.activeRegions.size());
    }
    const auto analysisSpan =
        std::span<const float>(preparation.analysisSignal.data(), preparation.analysisSignal.size());

    const auto regionVotes = pipeline_stages::analyzeFrameVotes(
        analysisSpan, preparation.activeRegions, config, input.sampleRate(), getMethods(), cancelRequested);
    if (!regionVotes)
    {
        return regionVotes.error();
    }

    const auto consensusResult = pipeline::buildPeriodConsensus(regionVotes.value(), config, cancelRequested);
    if (!consensusResult)
    {
        return consensusResult.error();
    }
    const auto &consensus = consensusResult.value();

    const auto anchorsByRegion =
        collectAnchorsByRegion(analysisSpan, preparation.activeRegions, config, cancelRequested);
    if (!anchorsByRegion)
    {
        return anchorsByRegion.error();
    }

    const auto walk = pipeline::walkVoicedRunBoundaries(
        consensus.runsByRegion, anchorsByRegion.value(), config, cancelRequested);
    if (!walk)
    {
        return walk.error();
    }

    if (diagnostics != nullptr)
    {
        diagnostics->totalFrameCount = consensus.telemetry.totalFrameCount;
        diagnostics->voicedFrameCount = consensus.telemetry.voicedFrameCount;
        diagnostics->skippedPeriodsOutsideRangeCount = walk.value().skippedPeriodsOutsideRangeCount;
        diagnostics->candidateBoundaryCount = walk.value().candidateAnchorCount;
    }

    auto build = pipeline_stages::runValidationStage(
        analysisSpan, walk.value().cycleSpans, input.sampleRate(), config, diagnostics, cancelRequested);
    if (!build)
    {
        return build.error();
    }

    if (diagnostics != nullptr)
    {
        diagnostics->refinedBoundaryCount = static_cast<int>(build.value().boundaries.size());
    }

    auto assembled = assembleDetectionResult(mode, config, std::move(build.value()));
    if (!assembled)
    {
        return assembled.error();
    }
    auto result = std::move(assembled.value());

    detail::populateTelemetry(
        result, consensus.telemetry, config,
        static_cast<int>(preparation.activeRegions.size()),
        walk.value().effectiveCycleLengthTolerance, walk.value().usedAdaptiveTolerance);

    return result;
}

core::Result<DetectionResult> Detector::rebuildFromSpans(const core::AudioBuffer &input, const Mode mode,
                                                         Config config, std::span<const CycleSpan> spans,
                                                         ValidationDiagnostics *diagnostics) const
{
    if (diagnostics != nullptr)
    {
        *diagnostics = {};
    }

    const auto inputRms = input.monoRms();
    if (!inputRms)
    {
        return inputRms.error();
    }
    const auto source = input.getMono();
    if (!source)
    {
        return source.error();
    }
    if (spans.empty())
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    DetectionResult result;
    result.mode = mode;
    result.cycles.reserve(spans.size());
    result.featureMatrix.reserve(spans.size());
    if (diagnostics != nullptr)
    {
        diagnostics->analysisRegionCount = 1;
        diagnostics->potentialCycleCount = static_cast<int>(spans.size());
        diagnostics->candidateBoundaryCount = static_cast<int>(spans.size() * 2U);
        diagnostics->refinedBoundaryCount = diagnostics->candidateBoundaryCount;
    }

    const auto sourceLength = static_cast<int>(source.value().size());
    for (size_t index = 0; index < spans.size(); ++index)
    {
        const auto &span = spans[index];
        if (span.startSample < 0 || span.endSample <= span.startSample || span.endSample > sourceLength)
        {
            if (diagnostics != nullptr)
            {
                ++diagnostics->rejectedOutOfRangeCount;
            }
            return core::makeError(core::ErrorCode::InvalidAudio);
        }

        const auto cycleSamples = dsp::extractLoop(source.value(), span.startSample, span.endSample);
        const auto features = analyzeCycleFeatures(cycleSamples, input.sampleRate(), config);
        if (!features)
        {
            if (diagnostics != nullptr)
            {
                ++diagnostics->rejectedSpectralErrorCount;
            }
            return features.error();
        }

        const auto cycleIndex = static_cast<int>(index);
        const auto cycleLength = span.endSample - span.startSample;
        const auto &feature = features.value();
        result.cycles.push_back({cycleIndex, span.startSample, span.endSample, cycleLength, feature.confidence,
                                 feature.rms, feature.estimatedF0Hz, feature.oddEvenRatio});
        result.featureMatrix.push_back(feature);
        if (diagnostics != nullptr)
        {
            ++diagnostics->acceptedCycleCount;
        }
    }

    result.boundaries = detail::collectCycleBoundaryEdges(result.cycles);
    if (mode == Mode::ScwLibrary)
    {
        detail::applyModeSpecificOutputs(result, config);
    }
    else if (mode == Mode::AllScw)
    {
        result.allScwRegions = detail::buildRegions(result.cycles, config);
    }

    const detail::FrameConsensusDiagnostics emptyConsensus{};
    detail::populateTelemetry(result, emptyConsensus, config,
                              1, config.cycleLengthTolerance, false);
    result.telemetry.candidateCountIn = static_cast<int>(spans.size());
    result.telemetry.candidateCountAfterPrefilter = static_cast<int>(spans.size());
    return result;
}

core::Result<FeatureVector> analyzeCycleFeatures(const std::span<const float> samples, const int sampleRate,
                                                 const Config &config)
{
    if (samples.empty() || sampleRate <= 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    std::vector<float> centeredSamples(samples.begin(), samples.end());
    const auto mean = std::accumulate(centeredSamples.begin(), centeredSamples.end(), 0.0) /
                      static_cast<double>(centeredSamples.size());
    for (auto &sample : centeredSamples)
    {
        sample -= static_cast<float>(mean);
    }
    const auto centeredSpan = std::span<const float>(centeredSamples);

    const auto spectral = detail::analyzeCycleSpectrum(centeredSpan, sampleRate);
    if (!spectral)
    {
        return spectral.error();
    }

    FeatureVector features;
    features.periodSamples = static_cast<float>(centeredSamples.size());
    features.rms = detail::computeWindowRms(centeredSpan);
    features.confidence = detail::clampUnit(1.0f - std::abs(centeredSpan.front()));
    features.spectralCentroidHz = spectral.value().centroidHz;
    features.spectralFlatness = spectral.value().flatness;
    features.spectralRolloffHz = spectral.value().rolloffHz;
    features.spectralBandwidthHz = spectral.value().bandwidthHz;
    features.estimatedF0Hz = detail::estimateCycleF0HzWithYin(centeredSpan, sampleRate, config);
    features.oddEvenRatio = dsp::computeOddEvenHarmonicRatio(centeredSpan, features.estimatedF0Hz, sampleRate);
    return features;
}

}
