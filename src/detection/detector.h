// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_DETECTOR_H
#define DAVID303TTL_WFCTTL_DETECTION_DETECTOR_H

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "detection_method.h"

namespace david303ttl::wfcTTL::detection {

class ZeroCrossingDetector;
class AutocorrelationDetector;
class SpectralDetector;

enum class Mode
{
    Analysis,
    ScwLibrary,
    AllScw
};

enum class ZeroCrossingMode
{
    Pos,
    Neg,
    Auto
};

struct Config
{
    int minCycleLength{core::constants::kDefaultMinCycleLength};
    int maxCycleLength{core::constants::kDefaultMaxCycleLength};
    float zcHysteresisRatio{core::constants::kDefaultZcHysteresisRatio};
    ZeroCrossingMode zcMode{ZeroCrossingMode::Auto};
    float cycleLengthTolerance{core::constants::kDefaultCycleLengthTolerance};
    bool adaptiveTolerance{false};
    float consensusThreshold{core::constants::kConsensusThreshold};
    float minCycleRms{core::constants::kMinInputRms};
    float maxBoundaryOffset{core::constants::kDetectionMaxBoundaryOffset};
    int maxCyclesModeC{core::constants::kDefaultMaxCyclesModeC};
    bool enableSpectral{true};
};

struct FeatureVector
{
    float periodSamples{0.0f};
    float rms{0.0f};
    float confidence{0.0f};
    float spectralCentroidHz{0.0f};
    float spectralFlatness{0.0f};
    float spectralRolloffHz{0.0f};
    float estimatedF0Hz{0.0f};
    float oddEvenRatio{0.0f};
    float spectralBandwidthHz{0.0f};
};

struct CycleSpan
{
    int startSample{0};
    int endSample{0};
};

struct Cycle
{
    int index{0};
    int startSample{0};
    int endSample{0};
    int lengthSamples{0};
    float confidence{0.0f};
    float rms{0.0f};
    float estimatedF0Hz{0.0f};
    float oddEvenRatio{0.0f};
};

struct UniformityDiagnostics
{
    bool isUniform{false};
    float medianPeriod{0.0f};
    float maxDeviationRatio{0.0f};
};

struct ScwRegion
{
    int startCycleIndex{0};
    int endCycleIndex{0};
    int cycleCount{0};
    float meanRms{0.0f};
};

struct Telemetry
{
    struct MethodDiagnostics
    {
        int candidateCount{0};
        float averageConfidence{0.0f};
        int estimatedPeriod{0};
        bool degraded{false};
    };

    struct DisagreementDiagnostics
    {
        int zcOnlyCount{0};
        int acOnlyCount{0};
        int spectralOnlyCount{0};
        int overlapAllCount{0};
        int overlapAnyTwoCount{0};
        float meanBoundarySpreadSamples{0.0f};
    };

    std::string mode;
    int candidateCountIn{0};
    int candidateCountAfterPrefilter{0};
    int cyclesDetected{0};
    bool uniformityOk{false};
    int regionCount{0};
    bool maxCyclesGuardHit{false};
    int maxCyclesLimit{0};
    int cyclesTruncatedByGuard{0};
    bool degradedInput{false};
    MethodDiagnostics zeroCrossing;
    MethodDiagnostics autocorrelation;
    MethodDiagnostics spectral;
    DisagreementDiagnostics disagreement;
    float voicedFrameFraction{0.0f};
    float effectiveCycleLengthTolerance{0.0f};
    bool usedAdaptiveTolerance{false};
};

struct ValidationDiagnostics
{
    int analysisRegionCount{0};
    int totalFrameCount{0};
    int voicedFrameCount{0};
    int skippedPeriodsOutsideRangeCount{0};
    int candidateBoundaryCount{0};
    int refinedBoundaryCount{0};
    int potentialCycleCount{0};
    int acceptedCycleCount{0};
    int rejectedOutOfRangeCount{0};
    int rejectedLowRmsCount{0};
    int rejectedBoundaryOffsetCount{0};
    int rejectedSpectralErrorCount{0};
};

enum class NotEnoughCyclesCause
{
    NoVoicedFrames,
    PeriodOutsideCycleLengthRange,
    RejectedByRms,
    RejectedByBoundaryOffset,
    RejectedOutOfRange,
    RejectedBySpectralError,
    InsufficientAcceptedCycles,
};

[[nodiscard]] NotEnoughCyclesCause classifyNotEnoughCyclesCause(const ValidationDiagnostics &diagnostics) noexcept;

[[nodiscard]] std::string formatNotEnoughCyclesDiagnostic(const ValidationDiagnostics &diagnostics,
                                                            const Config &config, int sampleRate);

[[nodiscard]] std::string formatValidationDiagnostics(const ValidationDiagnostics &diagnostics);

struct DetectionResult
{
    Mode mode{Mode::Analysis};
    std::vector<int> boundaries;
    std::vector<Cycle> cycles;
    std::vector<FeatureVector> featureMatrix;
    Telemetry telemetry;
    std::optional<UniformityDiagnostics> uniformityDiagnostics;
    std::vector<ScwRegion> allScwRegions;
};

class ZeroCrossingDetector
{
  public:
    core::Result<std::optional<PeriodVote>> estimatePeriod(std::span<const float> frame,
                                                           const Config &config) const;
};

class AutocorrelationDetector
{
  public:
    core::Result<std::optional<PeriodVote>> estimatePeriod(std::span<const float> frame,
                                                           const Config &config) const;
};

class SpectralDetector
{
  public:
    core::Result<std::optional<PeriodVote>> estimatePeriod(std::span<const float> frame,
                                                           int sampleRate,
                                                           const Config &config) const;
};

class Detector
{
  public:
    Detector();

    core::Result<DetectionResult> run(const core::AudioBuffer &input, Mode mode,
                                      Config config = Config(),
                                      ValidationDiagnostics *diagnostics = nullptr,
                                      const std::function<bool()> &cancelRequested = {}) const;
    core::Result<DetectionResult> rebuildFromSpans(const core::AudioBuffer &input, Mode mode, Config config,
                                                   std::span<const CycleSpan> spans,
                                                   ValidationDiagnostics *diagnostics = nullptr) const;

  private:
    void initializeDefaultMethods();

    [[nodiscard]] const std::vector<std::unique_ptr<IDetectionMethod>> &getMethods() const noexcept
    {
        return methods_;
    }

    std::vector<std::unique_ptr<IDetectionMethod>> methods_;
};

}

namespace david303ttl::wfcTTL::detection {

[[nodiscard]] core::Result<FeatureVector> analyzeCycleFeatures(std::span<const float> samples, int sampleRate,
                                                               const Config &config);

}

#endif
