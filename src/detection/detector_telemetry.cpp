// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detector_internal.h"
#include "detection/detection_method_adapters.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <utility>

#include "core/constants.h"

namespace david303ttl::wfcTTL::detection {

namespace detail {

namespace {

constexpr float kFallbackDeviationRatio = 1.0f;
constexpr size_t kRejectionCategoryCount = 4U;
constexpr int kMinPositiveSampleRate = 1;
constexpr int kMinPositiveCycleLength = 1;
constexpr int kDiagnosticThresholdPrecision = 2;
constexpr int kDiagnosticConstraintPrecision = 3;
constexpr int kDiagnosticHzPrecision = 1;

}

[[nodiscard]] UniformityDiagnostics computeUniformity(const std::vector<Cycle> &cycles,
                                                      const Config &config) noexcept
{
    UniformityDiagnostics diagnostics{};
    if (cycles.empty())
    {
        return diagnostics;
    }

    std::vector<int> lengths;
    lengths.reserve(cycles.size());
    for (const auto &cycle : cycles)
    {
        lengths.push_back(cycle.lengthSamples);
    }

    diagnostics.medianPeriod = medianOf(lengths);
    for (const auto &length : lengths)
    {
        const auto deviation = diagnostics.medianPeriod > core::constants::kZeroFloat
                                   ? std::abs(static_cast<float>(length) - diagnostics.medianPeriod) /
                                         diagnostics.medianPeriod
                                   : kFallbackDeviationRatio;
        diagnostics.maxDeviationRatio = std::max(diagnostics.maxDeviationRatio, deviation);
    }
    diagnostics.isUniform = diagnostics.maxDeviationRatio <= config.cycleLengthTolerance;
    return diagnostics;
}

[[nodiscard]] std::vector<ScwRegion> buildRegions(const std::vector<Cycle> &cycles,
                                                  const Config &config) noexcept
{
    std::vector<ScwRegion> regions;
    if (cycles.empty())
    {
        return regions;
    }

    ScwRegion current{};
    auto rmsSum = core::constants::kZeroFloat;
    const auto finishRegion = [&]() {
        current.meanRms = rmsSum / static_cast<float>(current.cycleCount);
        regions.push_back(current);
    };

    for (size_t index = 0U; index < cycles.size(); ++index)
    {
        if (index > 0U)
        {
            const auto gap = cycles[index].startSample - cycles[index - 1U].endSample;
            if (gap > config.maxCycleLength)
            {
                finishRegion();
                current = ScwRegion{static_cast<int>(index)};
                rmsSum = core::constants::kZeroFloat;
            }
        }

        current.endCycleIndex = static_cast<int>(index);
        ++current.cycleCount;
        rmsSum += cycles[index].rms;
    }

    finishRegion();
    return regions;
}

[[nodiscard]] std::string modeName(const Mode mode)
{
    switch (mode)
    {
    case Mode::Analysis:
        return "ANALYSIS";
    case Mode::ScwLibrary:
        return "SCW_LIBRARY";
    case Mode::AllScw:
        return "ALL_SCW";
    }

    return "ANALYSIS";
}

void applyModeSpecificOutputs(DetectionResult &result, const Config &config)
{
    if (result.mode == Mode::ScwLibrary)
    {
        result.uniformityDiagnostics = computeUniformity(result.cycles, config);
        return;
    }

    if (result.mode != Mode::AllScw)
    {
        return;
    }

    if (static_cast<int>(result.cycles.size()) > config.maxCyclesModeC)
    {
        const auto truncated = static_cast<int>(result.cycles.size()) - config.maxCyclesModeC;
        result.cycles.resize(static_cast<size_t>(config.maxCyclesModeC));
        result.featureMatrix.resize(static_cast<size_t>(config.maxCyclesModeC));
        for (size_t index = 0U; index < result.cycles.size(); ++index)
        {
            result.cycles[index].index = static_cast<int>(index);
        }
        result.boundaries = collectCycleBoundaryEdges(result.cycles);
        result.telemetry.maxCyclesGuardHit = true;
        result.telemetry.cyclesTruncatedByGuard = truncated;
    }

    result.allScwRegions = buildRegions(result.cycles, config);
}

void populateTelemetry(DetectionResult &result, const FrameConsensusDiagnostics &consensus,
                       const Config &config, const int analysisRegionCount,
                       const float effectiveCycleLengthTolerance,
                       const bool usedAdaptiveTolerance) noexcept
{
    const auto buildMethodDiag = [&](const size_t methodIndex) {
        Telemetry::MethodDiagnostics diag;
        diag.candidateCount = consensus.methodVoteCounts[methodIndex];
        diag.averageConfidence = consensus.methodAverageConfidences[methodIndex];
        diag.estimatedPeriod = consensus.methodMedianPeriods[methodIndex];
        diag.degraded = consensus.methodDegraded[methodIndex];
        return diag;
    };

    result.telemetry.mode = modeName(result.mode);
    result.telemetry.zeroCrossing = buildMethodDiag(constants::kZeroCrossingMethodIndex);
    result.telemetry.autocorrelation = buildMethodDiag(constants::kAutocorrelationMethodIndex);
    result.telemetry.spectral = buildMethodDiag(constants::kSpectralMethodIndex);

    result.telemetry.candidateCountIn =
        result.telemetry.zeroCrossing.candidateCount +
        result.telemetry.autocorrelation.candidateCount +
        result.telemetry.spectral.candidateCount;
    result.telemetry.candidateCountAfterPrefilter = consensus.voicedFrameCount;
    result.telemetry.cyclesDetected = static_cast<int>(result.cycles.size());
    result.telemetry.uniformityOk =
        result.uniformityDiagnostics.has_value() ? result.uniformityDiagnostics->isUniform : false;
    result.telemetry.regionCount =
        result.mode == Mode::AllScw ? static_cast<int>(result.allScwRegions.size()) : analysisRegionCount;
    result.telemetry.maxCyclesLimit = result.mode == Mode::AllScw ? config.maxCyclesModeC : core::constants::kZeroCount;
    result.telemetry.degradedInput =
        result.telemetry.zeroCrossing.degraded ||
        result.telemetry.autocorrelation.degraded ||
        (config.enableSpectral && result.telemetry.spectral.degraded);
    result.telemetry.disagreement = consensus.disagreement;
    result.telemetry.voicedFrameFraction =
        consensus.totalFrameCount > core::constants::kZeroCount
            ? clampUnit(static_cast<float>(consensus.voicedFrameCount) /
                        static_cast<float>(consensus.totalFrameCount))
            : core::constants::kZeroFloat;
    result.telemetry.effectiveCycleLengthTolerance = effectiveCycleLengthTolerance;
    result.telemetry.usedAdaptiveTolerance = usedAdaptiveTolerance;
}

}

NotEnoughCyclesCause classifyNotEnoughCyclesCause(const ValidationDiagnostics &diagnostics) noexcept
{
    if (diagnostics.potentialCycleCount <= core::constants::kZeroCount)
    {
        if (diagnostics.voicedFrameCount > core::constants::kZeroCount &&
            diagnostics.skippedPeriodsOutsideRangeCount > core::constants::kZeroCount)
        {
            return NotEnoughCyclesCause::PeriodOutsideCycleLengthRange;
        }
        if (diagnostics.totalFrameCount == core::constants::kZeroCount &&
            diagnostics.candidateBoundaryCount > core::constants::kZeroCount)
        {
            return NotEnoughCyclesCause::InsufficientAcceptedCycles;
        }
        if (diagnostics.voicedFrameCount == core::constants::kZeroCount)
        {
            return NotEnoughCyclesCause::NoVoicedFrames;
        }
        return NotEnoughCyclesCause::InsufficientAcceptedCycles;
    }

    const std::array<std::pair<NotEnoughCyclesCause, int>, detail::kRejectionCategoryCount> rejections{{
        {NotEnoughCyclesCause::RejectedByRms, diagnostics.rejectedLowRmsCount},
        {NotEnoughCyclesCause::RejectedByBoundaryOffset, diagnostics.rejectedBoundaryOffsetCount},
        {NotEnoughCyclesCause::RejectedOutOfRange, diagnostics.rejectedOutOfRangeCount},
        {NotEnoughCyclesCause::RejectedBySpectralError, diagnostics.rejectedSpectralErrorCount},
    }};

    auto dominantCause = NotEnoughCyclesCause::InsufficientAcceptedCycles;
    int dominantCount = core::constants::kZeroCount;
    for (const auto &[cause, count] : rejections)
    {
        if (count > dominantCount)
        {
            dominantCount = count;
            dominantCause = cause;
        }
    }

    if (dominantCount == core::constants::kZeroCount && diagnostics.skippedPeriodsOutsideRangeCount > core::constants::kZeroCount)
    {
        return NotEnoughCyclesCause::PeriodOutsideCycleLengthRange;
    }
    return dominantCause;
}

std::string formatNotEnoughCyclesDiagnostic(const ValidationDiagnostics &diagnostics, const Config &config,
                                            const int sampleRate)
{
    const auto effectiveSampleRate = std::max(detail::kMinPositiveSampleRate, sampleRate);
    const auto effectiveMinCycle = std::max(detail::kMinPositiveCycleLength, config.minCycleLength);
    const auto effectiveMaxCycle = std::max(effectiveMinCycle, config.maxCycleLength);
    const auto minHz = static_cast<double>(effectiveSampleRate) / static_cast<double>(effectiveMaxCycle);
    const auto maxHz = static_cast<double>(effectiveSampleRate) / static_cast<double>(effectiveMinCycle);

    std::ostringstream stream;
    switch (classifyNotEnoughCyclesCause(diagnostics))
    {
    case NotEnoughCyclesCause::NoVoicedFrames:
        stream << std::fixed << std::setprecision(detail::kDiagnosticThresholdPrecision);
        stream << "Not enough cycles: no voiced frames met consensus threshold " << config.consensusThreshold
               << " (" << diagnostics.voicedFrameCount << "/" << diagnostics.totalFrameCount << " frames voiced).";
        break;
    case NotEnoughCyclesCause::PeriodOutsideCycleLengthRange:
        stream << std::fixed << std::setprecision(detail::kDiagnosticHzPrecision);
        stream << "Too few single periods within [" << effectiveMinCycle << ", " << effectiveMaxCycle
               << "] samples (" << minHz << "-" << maxHz << " Hz). Widen the cycle length range and analyze again.";
        break;
    case NotEnoughCyclesCause::RejectedByRms:
        stream << std::fixed << std::setprecision(detail::kDiagnosticConstraintPrecision);
        stream << "Not enough cycles: " << diagnostics.rejectedLowRmsCount << " of "
               << diagnostics.potentialCycleCount << " candidate cycle(s) rejected by RMS below minCycleRms ("
               << config.minCycleRms << "); " << diagnostics.acceptedCycleCount << " accepted (need "
               << core::constants::kMinValidCyclesForExport << ").";
        break;
    case NotEnoughCyclesCause::RejectedByBoundaryOffset:
        stream << std::fixed << std::setprecision(detail::kDiagnosticConstraintPrecision);
        stream << "Not enough cycles: " << diagnostics.rejectedBoundaryOffsetCount << " of "
               << diagnostics.potentialCycleCount
               << " candidate cycle(s) rejected by boundary offset above maxBoundaryOffset ("
               << config.maxBoundaryOffset << "); " << diagnostics.acceptedCycleCount << " accepted (need "
               << core::constants::kMinValidCyclesForExport << ").";
        break;
    case NotEnoughCyclesCause::RejectedOutOfRange:
        stream << "Not enough cycles: " << diagnostics.rejectedOutOfRangeCount << " of "
               << diagnostics.potentialCycleCount << " candidate cycle(s) rejected outside cycle length range ["
               << effectiveMinCycle << ", " << effectiveMaxCycle << "]; " << diagnostics.acceptedCycleCount
               << " accepted (need " << core::constants::kMinValidCyclesForExport << ").";
        break;
    case NotEnoughCyclesCause::RejectedBySpectralError:
        stream << "Not enough cycles: " << diagnostics.rejectedSpectralErrorCount << " of "
               << diagnostics.potentialCycleCount << " candidate cycle(s) rejected by spectral analysis error; "
               << diagnostics.acceptedCycleCount << " accepted (need "
               << core::constants::kMinValidCyclesForExport << ").";
        break;
    case NotEnoughCyclesCause::InsufficientAcceptedCycles:
        stream << "Not enough cycles: only " << diagnostics.acceptedCycleCount << " accepted cycle(s) from "
               << diagnostics.potentialCycleCount << " candidate(s) (minimum "
               << core::constants::kMinValidCyclesForExport << " required).";
        break;
    }
    return stream.str();
}

std::string formatValidationDiagnostics(const ValidationDiagnostics &diagnostics)
{
    std::ostringstream stream;
    stream << "regions=" << diagnostics.analysisRegionCount
           << " totalFrames=" << diagnostics.totalFrameCount
           << " voicedFrames=" << diagnostics.voicedFrameCount
           << " skippedPeriodsOutsideRange=" << diagnostics.skippedPeriodsOutsideRangeCount
           << " candidateBoundaries=" << diagnostics.candidateBoundaryCount
           << " refinedBoundaries=" << diagnostics.refinedBoundaryCount
           << " potentialCycles=" << diagnostics.potentialCycleCount
           << " acceptedCycles=" << diagnostics.acceptedCycleCount
           << " rejectedOutOfRange=" << diagnostics.rejectedOutOfRangeCount
           << " rejectedLowRms=" << diagnostics.rejectedLowRmsCount
           << " rejectedBoundaryOffset=" << diagnostics.rejectedBoundaryOffsetCount
           << " rejectedSpectralError=" << diagnostics.rejectedSpectralErrorCount;
    return stream.str();
}

}
