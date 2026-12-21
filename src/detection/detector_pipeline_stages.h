// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_DETECTOR_PIPELINE_STAGES_H
#define DAVID303TTL_WFCTTL_DETECTION_DETECTOR_PIPELINE_STAGES_H

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "core/result.h"
#include "detection/detection_method_adapters.h"
#include "detection/detector.h"

namespace david303ttl::wfcTTL::detection::pipeline_stages {

struct AnalysisRegion
{
    int startSample{0};
    int endSample{0};
};

struct AnalysisFrame
{
    int startSample{0};
    int endSample{0};
    int centerSample{0};
};

struct FrameVotes
{
    int startSample{0};
    int endSample{0};
    int centerSample{0};
    std::array<std::optional<PeriodVote>, constants::kDefaultMethodCount> byMethod{};
};

struct RegionFrameVotes
{
    AnalysisRegion region{};
    std::vector<FrameVotes> frames;
};

struct LocalPeriod
{
    int centerSample{0};
    float periodSamples{0.0f};
    float score{0.0f};
};

struct VoicedRun
{
    int startSample{0};
    int endSample{0};
    std::vector<LocalPeriod> periods;
};

struct CycleSpan
{
    int startSample{0};
    int endSample{0};
};

struct CycleBuild
{
    std::vector<int> boundaries;
    std::vector<Cycle> cycles;
    std::vector<FeatureVector> features;
};

struct DetectionPreparation
{
    std::vector<float> analysisSignal;
    std::vector<AnalysisRegion> activeRegions;
};

struct FrameConsensusDiagnostics
{
    int totalFrameCount{0};
    int voicedFrameCount{0};
    std::array<int, constants::kDefaultMethodCount> methodVoteCounts{};
    std::array<float, constants::kDefaultMethodCount> methodAverageConfidences{};
    std::array<int, constants::kDefaultMethodCount> methodMedianPeriods{};
    std::array<bool, constants::kDefaultMethodCount> methodDegraded{};
    Telemetry::DisagreementDiagnostics disagreement{};
};

struct ConsensusResult
{
    std::vector<std::vector<VoicedRun>> runsByRegion;
    FrameConsensusDiagnostics telemetry;
};

struct BoundaryWalkResult
{
    std::vector<CycleSpan> cycleSpans;
    int skippedPeriodsOutsideRangeCount{0};
    int candidateAnchorCount{0};
    float effectiveCycleLengthTolerance{0.0f};
    bool usedAdaptiveTolerance{false};
};

[[nodiscard]] core::Result<DetectionPreparation> prepareDetection(
    std::span<const float> mono, const Config &config,
    const std::function<bool()> &cancelRequested = {});

[[nodiscard]] core::Result<std::vector<RegionFrameVotes>>
analyzeFrameVotes(std::span<const float> analysisSpan, const std::vector<AnalysisRegion> &activeRegions,
                  const Config &config, int sampleRate,
                  const std::vector<std::unique_ptr<IDetectionMethod>> &methods,
                  const std::function<bool()> &cancelRequested = {});

[[nodiscard]] core::Result<CycleBuild> runValidationStage(std::span<const float> mono,
                                                          std::span<const CycleSpan> spans,
                                                          int sampleRate, const Config &config,
                                                          ValidationDiagnostics *diagnostics,
                                                          const std::function<bool()> &cancelRequested = {});

}

#endif
