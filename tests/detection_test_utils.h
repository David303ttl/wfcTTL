// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef WFCTTL_TESTS_DETECTION_TEST_UTILS_H
#define WFCTTL_TESTS_DETECTION_TEST_UTILS_H

#include <optional>

#include "catch2/catch2.hpp"
#include "core/audio_buffer.h"
#include "detection/detector.h"
#include "detection/detector_internal.h"

namespace wfcttl::tests {

inline void requireDetectionResultsEqual(const david303ttl::wfcTTL::detection::DetectionResult &lhs,
                                         const david303ttl::wfcTTL::detection::DetectionResult &rhs)
{
    REQUIRE(lhs.mode == rhs.mode);
    REQUIRE(lhs.boundaries == rhs.boundaries);

    REQUIRE(lhs.cycles.size() == rhs.cycles.size());
    for (size_t index = 0U; index < lhs.cycles.size(); ++index)
    {
        const auto &a = lhs.cycles[index];
        const auto &b = rhs.cycles[index];
        INFO("cycle index=" << index);
        REQUIRE(a.index == b.index);
        REQUIRE(a.startSample == b.startSample);
        REQUIRE(a.endSample == b.endSample);
        REQUIRE(a.lengthSamples == b.lengthSamples);
        REQUIRE(a.confidence == b.confidence);
        REQUIRE(a.rms == b.rms);
        REQUIRE(a.estimatedF0Hz == b.estimatedF0Hz);
        REQUIRE(a.oddEvenRatio == b.oddEvenRatio);
    }

    REQUIRE(lhs.featureMatrix.size() == rhs.featureMatrix.size());
    for (size_t index = 0U; index < lhs.featureMatrix.size(); ++index)
    {
        const auto &a = lhs.featureMatrix[index];
        const auto &b = rhs.featureMatrix[index];
        INFO("feature index=" << index);
        REQUIRE(a.periodSamples == b.periodSamples);
        REQUIRE(a.rms == b.rms);
        REQUIRE(a.confidence == b.confidence);
        REQUIRE(a.spectralCentroidHz == b.spectralCentroidHz);
        REQUIRE(a.spectralFlatness == b.spectralFlatness);
        REQUIRE(a.spectralRolloffHz == b.spectralRolloffHz);
        REQUIRE(a.estimatedF0Hz == b.estimatedF0Hz);
        REQUIRE(a.oddEvenRatio == b.oddEvenRatio);
        REQUIRE(a.spectralBandwidthHz == b.spectralBandwidthHz);
    }

    REQUIRE(lhs.uniformityDiagnostics.has_value() == rhs.uniformityDiagnostics.has_value());
    if (lhs.uniformityDiagnostics.has_value())
    {
        REQUIRE(lhs.uniformityDiagnostics->isUniform == rhs.uniformityDiagnostics->isUniform);
        REQUIRE(lhs.uniformityDiagnostics->medianPeriod == rhs.uniformityDiagnostics->medianPeriod);
        REQUIRE(lhs.uniformityDiagnostics->maxDeviationRatio == rhs.uniformityDiagnostics->maxDeviationRatio);
    }

    REQUIRE(lhs.allScwRegions.size() == rhs.allScwRegions.size());
    for (size_t index = 0U; index < lhs.allScwRegions.size(); ++index)
    {
        const auto &a = lhs.allScwRegions[index];
        const auto &b = rhs.allScwRegions[index];
        REQUIRE(a.startCycleIndex == b.startCycleIndex);
        REQUIRE(a.endCycleIndex == b.endCycleIndex);
        REQUIRE(a.cycleCount == b.cycleCount);
        REQUIRE(a.meanRms == b.meanRms);
    }

    const auto &t1 = lhs.telemetry;
    const auto &t2 = rhs.telemetry;
    REQUIRE(t1.mode == t2.mode);
    REQUIRE(t1.candidateCountIn == t2.candidateCountIn);
    REQUIRE(t1.candidateCountAfterPrefilter == t2.candidateCountAfterPrefilter);
    REQUIRE(t1.cyclesDetected == t2.cyclesDetected);
    REQUIRE(t1.uniformityOk == t2.uniformityOk);
    REQUIRE(t1.regionCount == t2.regionCount);
    REQUIRE(t1.maxCyclesGuardHit == t2.maxCyclesGuardHit);
    REQUIRE(t1.maxCyclesLimit == t2.maxCyclesLimit);
    REQUIRE(t1.cyclesTruncatedByGuard == t2.cyclesTruncatedByGuard);
    REQUIRE(t1.degradedInput == t2.degradedInput);
    REQUIRE(t1.voicedFrameFraction == t2.voicedFrameFraction);
    REQUIRE(t1.effectiveCycleLengthTolerance == t2.effectiveCycleLengthTolerance);
    REQUIRE(t1.usedAdaptiveTolerance == t2.usedAdaptiveTolerance);

    const auto requireMethodDiagEqual = [](const auto &a, const auto &b) {
        REQUIRE(a.candidateCount == b.candidateCount);
        REQUIRE(a.averageConfidence == b.averageConfidence);
        REQUIRE(a.estimatedPeriod == b.estimatedPeriod);
        REQUIRE(a.degraded == b.degraded);
    };
    requireMethodDiagEqual(t1.zeroCrossing, t2.zeroCrossing);
    requireMethodDiagEqual(t1.autocorrelation, t2.autocorrelation);
    requireMethodDiagEqual(t1.spectral, t2.spectral);

    REQUIRE(t1.disagreement.zcOnlyCount == t2.disagreement.zcOnlyCount);
    REQUIRE(t1.disagreement.acOnlyCount == t2.disagreement.acOnlyCount);
    REQUIRE(t1.disagreement.spectralOnlyCount == t2.disagreement.spectralOnlyCount);
    REQUIRE(t1.disagreement.overlapAllCount == t2.disagreement.overlapAllCount);
    REQUIRE(t1.disagreement.overlapAnyTwoCount == t2.disagreement.overlapAnyTwoCount);
    REQUIRE(t1.disagreement.meanBoundarySpreadSamples == t2.disagreement.meanBoundarySpreadSamples);
}

inline void requireDetectorDeterminismAndParallelEquivalence(
    const david303ttl::wfcTTL::detection::Detector &detector,
    const david303ttl::wfcTTL::core::AudioBuffer &input,
    const david303ttl::wfcTTL::detection::Mode mode,
    const david303ttl::wfcTTL::detection::Config &config,
    const size_t minCycles = 1U)
{
    namespace detection = david303ttl::wfcTTL::detection;

    std::optional<detection::DetectionResult> parallelFirst;
    std::optional<detection::DetectionResult> parallelSecond;
    {
        const detection::detail::ScopedDetectorParallelOverride parallelOn(true);
        const auto runA = detector.run(input, mode, config);
        const auto runB = detector.run(input, mode, config);
        REQUIRE(runA);
        REQUIRE(runB);
        parallelFirst = runA.value();
        parallelSecond = runB.value();
    }

    std::optional<detection::DetectionResult> sequentialRun;
    {
        const detection::detail::ScopedDetectorParallelOverride parallelOff(false);
        const auto runSeq = detector.run(input, mode, config);
        REQUIRE(runSeq);
        sequentialRun = runSeq.value();
    }

    REQUIRE(parallelFirst->cycles.size() >= minCycles);
    requireDetectionResultsEqual(*parallelFirst, *parallelSecond);
    requireDetectionResultsEqual(*parallelFirst, *sequentialRun);
}

}

#endif
