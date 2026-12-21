// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "detection_corpus.h"
#include "detection_test_utils.h"
#include "test_utils.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <random>
#include <string_view>
#include <vector>

#include "core/audio_buffer.h"
#include "detection/detector.h"
#include "detection/detector_internal.h"
#include "detection/detection_method_adapters.h"
#include "detection/pipeline_consensus.h"
#include "detection/pipeline_refinement.h"
#include "detection/pipeline_validation.h"
#include "dsp/primitives.h"
#include "dsp/analysis.h"
#include "dsp/work_buffer.h"

namespace core = david303ttl::wfcTTL::core;
namespace detection = david303ttl::wfcTTL::detection;
namespace dsp = david303ttl::wfcTTL::dsp;

namespace {

constexpr int kTestSampleRate = 48000;
constexpr int kSinePeriodSamples = 480;
constexpr float kTwoPi = 6.28318530717958647692f;

constexpr int kDetectionMinCycleLength = 400;
constexpr int kDetectionMaxCycleLength = 560;
constexpr int kNoisyFixtureCycles = 20;
constexpr int kConsensusFixtureCycles = 28;
constexpr float kLowNoiseAmount = 0.01f;
constexpr uint32_t kConsensusNoiseSeed = 123;
constexpr int kAllScwGapSilenceSamples = 4800;
constexpr int kAllScwGapStretchSamples = 6000;
constexpr int kAllScwGapMaxCycles = 20;

constexpr int kAllScwMaxCycles = 8;

constexpr float kExpectedFundamentalHz = 100.0f;
constexpr float kExpectedF0ToleranceHz = 6.0f;
constexpr uint32_t kYinNoisySeed = 31415;
constexpr int kYinFixtureCycles = 24;
constexpr float kYinNoisyAmount = 0.02f;
constexpr float kOddEvenExpectedLowerBound = 1.2f;
constexpr int kYinDetectorFixtureCycles = 64;
constexpr int kManualSpanStart = 100;
constexpr int kManualSpanLength = 320;

using wfcttl::tests::makeSine;

std::vector<float> addNoise(const std::vector<float> &input, const float amount, const uint32_t seed)
{
    std::vector<float> output = input;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> noise(-amount, amount);
    for (auto &sample : output)
    {
        sample += noise(rng);
    }
    return output;
}

using wfcttl::tests::makeMonoBuffer;

float medianValue(std::vector<float> values)
{
    REQUIRE_FALSE(values.empty());
    std::sort(values.begin(), values.end());
    return values[values.size() / 2U];
}

}

TEST_CASE("Detector contracts, telemetry and determinism", "[detection][yin][harmonics][determinism][telemetry][errors]")
{
    detection::Detector detector;
    detection::Config config;
    config.minCycleLength = kDetectionMinCycleLength;
    config.maxCycleLength = kDetectionMaxCycleLength;
    const auto input = makeMonoBuffer(
        addNoise(makeSine(kSinePeriodSamples, kConsensusFixtureCycles), kLowNoiseAmount, kConsensusNoiseSeed));

    config.maxCyclesModeC = kAllScwMaxCycles;

    const auto analysis = detector.run(input, detection::Mode::Analysis, config);
    REQUIRE(analysis);
    REQUIRE(analysis.value().cycles.size() >= 8);
    REQUIRE(analysis.value().featureMatrix.size() == analysis.value().cycles.size());
    REQUIRE(analysis.value().telemetry.mode == "ANALYSIS");
    REQUIRE(analysis.value().telemetry.cyclesDetected == static_cast<int>(analysis.value().cycles.size()));
    REQUIRE(analysis.value().telemetry.zeroCrossing.candidateCount > 0);
    REQUIRE_FALSE(analysis.value().telemetry.usedAdaptiveTolerance);

    const auto repeat = detector.run(input, detection::Mode::Analysis, config);
    REQUIRE(repeat);
    REQUIRE(repeat.value().boundaries == analysis.value().boundaries);

    const auto library = detector.run(input, detection::Mode::ScwLibrary, config);
    REQUIRE(library);
    REQUIRE(library.value().uniformityDiagnostics.has_value());

    const auto allScw = detector.run(input, detection::Mode::AllScw, config);
    REQUIRE(allScw);
    REQUIRE(allScw.value().telemetry.maxCyclesLimit == kAllScwMaxCycles);
    REQUIRE(allScw.value().telemetry.maxCyclesGuardHit);
    REQUIRE(allScw.value().telemetry.cyclesTruncatedByGuard > 0);
    REQUIRE(allScw.value().allScwRegions.size() >= 1);

    namespace corpus = david303ttl::wfcTTL::tests::corpus;
    corpus::VariantOptions gapOpts;
    gapOpts.silenceGapSamples = kAllScwGapSilenceSamples;
    const auto gapped = corpus::makePeriodicSignal(
        "all_scw_gap", corpus::WaveformKind::Sine, static_cast<double>(kSinePeriodSamples),
        (kAllScwGapStretchSamples * 2) + kAllScwGapSilenceSamples, gapOpts);

    detection::Config gapConfig = config;
    gapConfig.maxCyclesModeC = kAllScwGapMaxCycles;
    const auto gapResult = detector.run(gapped.buffer, detection::Mode::AllScw, gapConfig);
    REQUIRE(gapResult);
    REQUIRE(gapResult.value().telemetry.maxCyclesGuardHit);
    REQUIRE(gapResult.value().cycles.size() == static_cast<size_t>(kAllScwGapMaxCycles));
    REQUIRE(gapResult.value().featureMatrix.size() == static_cast<size_t>(kAllScwGapMaxCycles));
    REQUIRE(gapResult.value().allScwRegions.size() == 2U);

    REQUIRE(gapResult.value().boundaries ==
            detection::detail::collectCycleBoundaryEdges(gapResult.value().cycles));
    REQUIRE(gapResult.value().boundaries.size() > gapResult.value().cycles.size() + 1U);

    const std::vector<detection::CycleSpan> spans{
        {kManualSpanStart, kManualSpanStart + kManualSpanLength},
        {kManualSpanStart + kManualSpanLength + 64, kManualSpanStart + 2 * kManualSpanLength + 64},
        {kManualSpanStart + 2 * kManualSpanLength + 48, kManualSpanStart + 3 * kManualSpanLength + 48}};

    const auto rebuiltA = detector.rebuildFromSpans(input, detection::Mode::Analysis, config, spans);
    REQUIRE(rebuiltA);
    REQUIRE(rebuiltA.value().cycles.size() == spans.size());
    for (size_t i = 0; i < rebuiltA.value().cycles.size(); ++i)
    {
        REQUIRE(rebuiltA.value().cycles[i].startSample == spans[i].startSample);
        REQUIRE(rebuiltA.value().cycles[i].endSample == spans[i].endSample);
    }
    REQUIRE(rebuiltA.value().cycles[0].endSample < rebuiltA.value().cycles[1].startSample);
    REQUIRE(rebuiltA.value().cycles[2].startSample < rebuiltA.value().cycles[1].endSample);

    const auto &telemetry = rebuiltA.value().telemetry;
    REQUIRE(telemetry.mode == "ANALYSIS");
    REQUIRE(telemetry.cyclesDetected == static_cast<int>(spans.size()));
    REQUIRE(telemetry.candidateCountIn == static_cast<int>(spans.size()));
    REQUIRE(telemetry.candidateCountAfterPrefilter == static_cast<int>(spans.size()));
    REQUIRE(telemetry.zeroCrossing.candidateCount == 0);
    REQUIRE(telemetry.autocorrelation.candidateCount == 0);
    REQUIRE(telemetry.spectral.candidateCount == 0);


    const std::vector<detection::CycleSpan> invalidSpans{{0, kManualSpanLength},
                                                  {static_cast<int>(input.numFrames()) - 10,
                                                   static_cast<int>(input.numFrames()) + 10}};
    const auto rebuilt = detector.rebuildFromSpans(input, detection::Mode::Analysis, config, invalidSpans);
    REQUIRE_FALSE(rebuilt);
    REQUIRE(rebuilt.error().code == core::ErrorCode::InvalidAudio);

    const auto cleanBuffer = makeMonoBuffer(addNoise(makeSine(kSinePeriodSamples, kYinDetectorFixtureCycles),
                                                     kLowNoiseAmount, kConsensusNoiseSeed));
    const auto clean = detector.run(cleanBuffer, detection::Mode::Analysis, config);
    REQUIRE(clean);
    std::vector<float> cleanF0;
    cleanF0.reserve(clean.value().featureMatrix.size());
    for (const auto &feature : clean.value().featureMatrix)
    {
        cleanF0.push_back(feature.estimatedF0Hz);
    }
    REQUIRE(medianValue(cleanF0) == Approx(kExpectedFundamentalHz).margin(kExpectedF0ToleranceHz));

    const auto noisyBuffer = makeMonoBuffer(addNoise(makeSine(kSinePeriodSamples, kYinDetectorFixtureCycles),
                                                     kYinNoisyAmount, kYinNoisySeed));
    const auto noisy = detector.run(noisyBuffer, detection::Mode::Analysis, config);
    REQUIRE(noisy);
    std::vector<float> noisyF0;
    noisyF0.reserve(noisy.value().featureMatrix.size());
    for (const auto &feature : noisy.value().featureMatrix)
    {
        noisyF0.push_back(feature.estimatedF0Hz);
    }
    REQUIRE(medianValue(noisyF0) == Approx(kExpectedFundamentalHz).margin(kExpectedF0ToleranceHz * 1.5f));

    std::vector<float> unstable(static_cast<size_t>(kSinePeriodSamples * kYinFixtureCycles), 0.0f);
    for (size_t i = 0; i < unstable.size(); ++i)
    {
        const auto phaseA = kTwoPi * static_cast<float>(i) / static_cast<float>(kSinePeriodSamples);
        const auto phaseB =
            kTwoPi * 1.37f * static_cast<float>(i) / static_cast<float>(kSinePeriodSamples);
        unstable[i] = 0.5f * std::sin(phaseA) + 0.5f * std::sin(phaseB);
    }
    const auto unstableYinA = dsp::estimateFundamentalYin(unstable, kTestSampleRate, config.minCycleLength,
                                                          config.maxCycleLength, core::constants::kYinThreshold,
                                                          core::constants::kYinConfidenceFloor);
    REQUIRE_FALSE(unstableYinA.valid);


    std::vector<float> harmonic(static_cast<size_t>(kSinePeriodSamples * (kYinFixtureCycles + 6)), 0.0f);
    for (size_t i = 0; i < harmonic.size(); ++i)
    {
        const auto phase = kTwoPi * static_cast<float>(i) / static_cast<float>(kSinePeriodSamples);
        harmonic[i] = 0.7f * std::sin(phase) + 0.45f * std::sin(phase * 3.0f) +
                      0.15f * std::sin(phase * 2.0f);
    }

    const auto result = detector.run(makeMonoBuffer(addNoise(harmonic, kLowNoiseAmount, 2718U)),
                                     detection::Mode::Analysis, config);
    REQUIRE(result);
    std::vector<float> ratios;
    ratios.reserve(result.value().featureMatrix.size());
    for (const auto &feature : result.value().featureMatrix)
    {
        ratios.push_back(feature.oddEvenRatio);
    }
    REQUIRE(medianValue(ratios) > kOddEvenExpectedLowerBound);

    namespace corpus = david303ttl::wfcTTL::tests::corpus;
    constexpr std::array<std::string_view, 5> kDeterministicCorpusSignals{
        "sine_437",
        "harmonic_strong_second_437",
        "sine_437_gap",
        "sine_glide_437_to_220",
        "sine_step_437_to_192",
    };

    const bool defaultParallel = detection::detail::detectorParallelEnabled();
    {
        const detection::detail::ScopedDetectorParallelOverride forceParallel(true);
        REQUIRE(detection::detail::detectorParallelEnabled());
        const detection::detail::ScopedDetectorParallelOverride forceSequential(false);
        REQUIRE_FALSE(detection::detail::detectorParallelEnabled());
    }
    REQUIRE(detection::detail::detectorParallelEnabled() == defaultParallel);

    const auto corpusSignals = corpus::buildDetectionCorpus();
    detection::Config corpusConfig;
    corpusConfig.maxCyclesModeC = kAllScwMaxCycles;

    for (const auto targetName : kDeterministicCorpusSignals)
    {
        const auto it = std::find_if(corpusSignals.begin(), corpusSignals.end(),
                                     [targetName](const corpus::CorpusSignal &signal) {
                                         return signal.name == targetName;
                                     });
        REQUIRE(it != corpusSignals.end());
        INFO("Corpus signal: " << it->name);

        wfcttl::tests::requireDetectorDeterminismAndParallelEquivalence(detector, it->buffer, detection::Mode::Analysis,
                                                                        corpusConfig);
        if (targetName == kDeterministicCorpusSignals.front())
        {
            for (const auto mode : {detection::Mode::ScwLibrary, detection::Mode::AllScw})
            {
                wfcttl::tests::requireDetectorDeterminismAndParallelEquivalence(detector, it->buffer, mode, corpusConfig);
            }
        }
    }

    const auto telemetryRun = detector.run(input, detection::Mode::Analysis, config);
    REQUIRE(telemetryRun);

    const auto &analysisTelemetry = telemetryRun.value().telemetry;
    REQUIRE(analysisTelemetry.mode == "ANALYSIS");
    REQUIRE(analysisTelemetry.cyclesDetected == static_cast<int>(telemetryRun.value().cycles.size()));
    REQUIRE(analysisTelemetry.cyclesDetected == static_cast<int>(telemetryRun.value().boundaries.size()) - 1);
    REQUIRE(analysisTelemetry.candidateCountAfterPrefilter <= analysisTelemetry.candidateCountIn);
    REQUIRE_FALSE(telemetryRun.value().uniformityDiagnostics.has_value());
    REQUIRE_FALSE(analysisTelemetry.uniformityOk);
    REQUIRE_FALSE(analysisTelemetry.degradedInput);
    REQUIRE(analysisTelemetry.voicedFrameFraction > 0.0f);
    REQUIRE(analysisTelemetry.voicedFrameFraction <= 1.0f);

    const auto requireMethod = [&](const auto &method, const int expectedPeriod) {
        REQUIRE(method.averageConfidence <= 1.0f);
        REQUIRE(method.estimatedPeriod > 0);
        REQUIRE(std::abs(method.estimatedPeriod - expectedPeriod) < expectedPeriod);
        REQUIRE_FALSE(method.degraded);
    };
    requireMethod(analysisTelemetry.zeroCrossing, kSinePeriodSamples);
    requireMethod(analysisTelemetry.autocorrelation, kSinePeriodSamples);
    requireMethod(analysisTelemetry.spectral, kSinePeriodSamples);
    REQUIRE(analysisTelemetry.zeroCrossing.candidateCount > 0);
    REQUIRE(analysisTelemetry.zeroCrossing.candidateCount + analysisTelemetry.autocorrelation.candidateCount +
                analysisTelemetry.spectral.candidateCount == analysisTelemetry.candidateCountIn);
    const auto &disagreement = analysisTelemetry.disagreement;
    const auto totalAnchors = disagreement.zcOnlyCount + disagreement.acOnlyCount +
                              disagreement.spectralOnlyCount + disagreement.overlapAnyTwoCount +
                              disagreement.overlapAllCount;
    REQUIRE(totalAnchors <= analysisTelemetry.candidateCountIn);
    REQUIRE(disagreement.meanBoundarySpreadSamples <= static_cast<float>(config.maxCycleLength));

    
    std::vector<float> silentInput(kSinePeriodSamples * 10, 0.0f);
    const auto buffer = makeMonoBuffer(silentInput);
    
    const auto silentResult = detector.run(buffer, detection::Mode::Analysis, config);
    
    REQUIRE_FALSE(silentResult);
    REQUIRE((silentResult.error().code == core::ErrorCode::AudioTooShort ||
             silentResult.error().code == core::ErrorCode::InputTooSilent));
    
    std::vector<float> shortInput(100, 0.5f);
    const auto shortBuffer = makeMonoBuffer(shortInput);
    
    const auto shortResult = detector.run(shortBuffer, detection::Mode::Analysis, config);
    
    REQUIRE_FALSE(shortResult);
    REQUIRE((shortResult.error().code == core::ErrorCode::AudioTooShort ||
            shortResult.error().code == core::ErrorCode::InputTooSilent));
    
    const std::vector<detection::CycleSpan> belowMinimumSpans{{100, 420}, {500, 820}};

    const auto belowMinimumResult = detector.rebuildFromSpans(input, detection::Mode::Analysis, config, belowMinimumSpans);

    REQUIRE(belowMinimumResult);
    REQUIRE(belowMinimumResult.value().cycles.size() == belowMinimumSpans.size());
}

TEST_CASE("Per-method period votes and frame grid", "[detection][period-vote]")
{
    detection::Config config;
    config.minCycleLength = 64;
    config.maxCycleLength = 2048;

    const int frameLength = detection::detail::computeAnalysisFrameLength(config);
    REQUIRE(frameLength >= 3 * config.maxCycleLength);
    const int hop = detection::detail::computeAnalysisHopSamples(frameLength);
    REQUIRE(hop == frameLength / core::constants::kDetectionFrameHopDivisor);

    const auto gridFrames = detection::detail::buildFrameGrid(1000, 49000, config);
    REQUIRE(gridFrames.size() >= 20U);
    REQUIRE(gridFrames.front().startSample == 1000);
    REQUIRE(gridFrames.back().endSample == 49000);
    for (std::size_t i = 0; i < gridFrames.size(); ++i)
    {
        REQUIRE(gridFrames[i].endSample - gridFrames[i].startSample == frameLength);
        REQUIRE(gridFrames[i].centerSample == gridFrames[i].startSample + (frameLength / 2));
        if (i > 0U)
        {
            REQUIRE(gridFrames[i].centerSample > gridFrames[i - 1U].centerSample);
        }
    }

    const auto repeat = detection::detail::buildFrameGrid(1000, 49000, config);
    REQUIRE(repeat.size() == gridFrames.size());
    for (std::size_t i = 0; i < gridFrames.size(); ++i)
    {
        REQUIRE(repeat[i].startSample == gridFrames[i].startSample);
        REQUIRE(repeat[i].endSample == gridFrames[i].endSample);
        REQUIRE(repeat[i].centerSample == gridFrames[i].centerSample);
    }

    const auto shortRegion = detection::detail::buildFrameGrid(500, 2500, config);
    REQUIRE(shortRegion.size() == 1U);
    REQUIRE(shortRegion.front().startSample == 500);
    REQUIRE(shortRegion.front().endSample == 2500);
    REQUIRE(shortRegion.front().centerSample == 1500);

    const auto tinyRegion = detection::detail::buildFrameGrid(0, core::constants::kDetectionMinPeriodSamples, config);
    REQUIRE(tinyRegion.empty());

    namespace corpus = david303ttl::wfcTTL::tests::corpus;
    constexpr float kRelativePeriodTolerance = 0.005f;
    constexpr float kGlideRelativeTolerance = 0.015f;
    constexpr float kMaxNoiseVoteConfidence = 0.25f;

    detection::ZeroCrossingMethodAdapter zcAdapter(detection::ZeroCrossingDetector{});
    detection::AutocorrelationMethodAdapter acAdapter(detection::AutocorrelationDetector{});
    detection::SpectralMethodAdapter specAdapter(detection::SpectralDetector{});

    const std::array<const detection::IDetectionMethod *, 3> methods{
        &zcAdapter, &acAdapter, &specAdapter};

    config = detection::Config{};
    config.minCycleLength = 512;
    config.maxCycleLength = 2048;

    const auto corpusSignals = corpus::buildDetectionCorpus();
    for (const auto &signal : corpusSignals)
    {
        const auto &samples = signal.buffer.samples();
        const detection::DetectionMethodContext context{signal.buffer.sampleRate(), &config};

        if (!signal.isPeriodic)
        {
            const auto frames = detection::detail::buildFrameGrid(0, signal.buffer.numFrames(), config);
            REQUIRE_FALSE(frames.empty());
            for (const auto *method : methods)
            {
                for (const auto &frame : frames)
                {
                    const auto span = std::span<const float>(
                        samples.data() + frame.startSample,
                        static_cast<std::size_t>(frame.endSample - frame.startSample));
                    const auto voteResult = method->estimatePeriod(span, context);
                    REQUIRE(voteResult);
                    INFO("Signal: " << signal.name << ", method: " << method->id());
                    if (voteResult.value().has_value())
                    {
                        REQUIRE(voteResult.value()->confidence < kMaxNoiseVoteConfidence);
                    }
                }
            }
            continue;
        }

        const bool isGlide = signal.name.find("glide") != std::string::npos;
        const bool isStep = signal.name.find("step") != std::string::npos;

        if (!isGlide && !isStep)
        {
            for (const auto &stretch : signal.voicedStretches)
            {
                const auto frames =
                    detection::detail::buildFrameGrid(stretch.startSample, stretch.endSample, config);
                REQUIRE_FALSE(frames.empty());
                const double expectedPeriod = stretch.startPeriodSamples;

                for (const auto *method : methods)
                {
                    for (const auto &frame : frames)
                    {
                        const auto span = std::span<const float>(
                            samples.data() + frame.startSample,
                            static_cast<std::size_t>(frame.endSample - frame.startSample));
                        const auto voteResult = method->estimatePeriod(span, context);
                        REQUIRE(voteResult);
                        INFO("Signal: " << signal.name << ", method: " << method->id()
                                        << ", center: " << frame.centerSample
                                        << ", expected: " << expectedPeriod);
                        REQUIRE(voteResult.value().has_value());
                        const auto &vote = *voteResult.value();
                        INFO("Voted period: " << vote.periodSamples << ", confidence: " << vote.confidence);
                        REQUIRE(vote.confidence >= core::constants::kDetectionMinAutocorrelation);

                        const double relErrFull =
                            std::abs(static_cast<double>(vote.periodSamples) - expectedPeriod) /
                            expectedPeriod;
                        if (signal.hasSubmultipleCrossings && method->id() == "zero_crossing")
                        {
                            const double halfPeriod = expectedPeriod * 0.5;
                            const double relErrHalf =
                                std::abs(static_cast<double>(vote.periodSamples) - halfPeriod) /
                                halfPeriod;
                            REQUIRE(relErrHalf <= kRelativePeriodTolerance);
                            REQUIRE(relErrFull > kRelativePeriodTolerance);
                        }
                        else
                        {
                            REQUIRE(relErrFull <= kRelativePeriodTolerance);
                        }
                    }
                }
            }
        }
        else if (isStep)
        {
            const auto &stretch = signal.voicedStretches.front();
            int stepSample = -1;
            for (std::size_t i = 1; i < signal.expectedCycles.size(); ++i)
            {
                if (std::abs(signal.expectedCycles[i].exactPeriodSamples -
                             signal.expectedCycles[i - 1U].exactPeriodSamples) > 1.0)
                {
                    stepSample = signal.expectedCycles[i].startSample;
                    break;
                }
            }
            REQUIRE(stepSample > 0);
            const auto frames = detection::detail::buildFrameGrid(stretch.startSample, stretch.endSample, config);
            for (const auto *method : methods)
            {
                for (const auto &frame : frames)
                {
                    if (frame.endSample > stepSample && frame.startSample < stepSample)
                    {
                        continue;
                    }
                    const double expectedPeriod = frame.endSample <= stepSample
                                                      ? stretch.startPeriodSamples
                                                      : stretch.endPeriodSamples;
                    const auto span = std::span<const float>(
                        samples.data() + frame.startSample,
                        static_cast<std::size_t>(frame.endSample - frame.startSample));
                    const auto voteResult = method->estimatePeriod(span, context);
                    REQUIRE(voteResult);
                    INFO("Signal: " << signal.name << ", method: " << method->id()
                                    << ", center: " << frame.centerSample);
                    REQUIRE(voteResult.value().has_value());
                    const double relErr =
                        std::abs(static_cast<double>(voteResult.value()->periodSamples) - expectedPeriod) /
                        expectedPeriod;
                    REQUIRE(relErr <= kRelativePeriodTolerance);
                }
            }
        }
        else
        {
            detection::Config glideConfig = config;
            glideConfig.maxCycleLength = 600;
            const detection::DetectionMethodContext glideContext{signal.buffer.sampleRate(), &glideConfig};
            const auto &stretch = signal.voicedStretches.front();
            const auto frames =
                detection::detail::buildFrameGrid(stretch.startSample, stretch.endSample, glideConfig);
            REQUIRE_FALSE(frames.empty());
            const double alpha = (stretch.endPeriodSamples - stretch.startPeriodSamples) /
                                 static_cast<double>(signal.buffer.numFrames() - 1);
            for (const auto *method : methods)
            {
                for (const auto &frame : frames)
                {
                    const double expectedAtCenter =
                        stretch.startPeriodSamples + alpha * static_cast<double>(frame.centerSample);
                    const auto span = std::span<const float>(
                        samples.data() + frame.startSample,
                        static_cast<std::size_t>(frame.endSample - frame.startSample));
                    const auto voteResult = method->estimatePeriod(span, glideContext);
                    REQUIRE(voteResult);
                    INFO("Signal: " << signal.name << ", method: " << method->id()
                                    << ", center: " << frame.centerSample
                                    << ", expected: " << expectedAtCenter);
                    REQUIRE(voteResult.value().has_value());
                    const double relErr =
                        std::abs(static_cast<double>(voteResult.value()->periodSamples) - expectedAtCenter) /
                        expectedAtCenter;
                    REQUIRE(relErr <= kGlideRelativeTolerance);
                }
            }
        }
    }

    std::vector<float> silence(8192, 0.0f);
    const detection::DetectionMethodContext context{kTestSampleRate, &config};
    for (const auto *method : methods)
    {
        const auto vote = method->estimatePeriod(silence, context);
        REQUIRE(vote);
        REQUIRE_FALSE(vote.value().has_value());
    }

    auto spectralOffConfig = config;
    spectralOffConfig.enableSpectral = false;
    const auto sine = makeSine(437, 20);
    const detection::DetectionMethodContext spectralOffContext{kTestSampleRate, &spectralOffConfig};
    const auto specDisabled = specAdapter.estimatePeriod(sine, spectralOffContext);
    REQUIRE(specDisabled);
    REQUIRE_FALSE(specDisabled.value().has_value());

    const detection::DetectionMethodContext nullContext{kTestSampleRate, nullptr};
    for (const auto *method : methods)
    {
        const auto invalid = method->estimatePeriod(sine, nullContext);
        REQUIRE_FALSE(invalid);
        REQUIRE(invalid.error().code == core::ErrorCode::InvalidArgument);
    }

    auto nonFinite = sine;
    nonFinite[100] = std::numeric_limits<float>::quiet_NaN();
    for (const auto *method : methods)
    {
        const auto invalidAudio = method->estimatePeriod(nonFinite, context);
        REQUIRE_FALSE(invalidAudio);
        REQUIRE(invalidAudio.error().code == core::ErrorCode::InvalidAudio);
    }

    detection::Config posConfig = config;
    posConfig.zcMode = detection::ZeroCrossingMode::Pos;
    const auto posVote = zcAdapter.estimatePeriod(sine, {kTestSampleRate, &posConfig});
    REQUIRE(posVote);
    REQUIRE(posVote.value().has_value());
    REQUIRE(posVote.value()->periodSamples == Approx(437.0f).epsilon(0.005f));

    detection::Config negConfig = config;
    negConfig.zcMode = detection::ZeroCrossingMode::Neg;
    const auto negVote = zcAdapter.estimatePeriod(sine, {kTestSampleRate, &negConfig});
    REQUIRE(negVote);
    REQUIRE(negVote.value().has_value());
    REQUIRE(negVote.value()->periodSamples == Approx(437.0f).epsilon(0.005f));

    const auto minBound = corpus::makePeriodicSignal(
        "min_bound", corpus::WaveformKind::Sine,
        static_cast<double>(core::constants::kDetectionMinPeriodSamples), 6144);
    const auto maxBound = corpus::makePeriodicSignal(
        "max_bound", corpus::WaveformKind::Sine, static_cast<double>(config.maxCycleLength), 6144);
    for (const auto *method : methods)
    {
        const auto minVote = method->estimatePeriod(minBound.buffer.samples(), context);
        REQUIRE(minVote);
        REQUIRE(minVote.value().has_value());
        REQUIRE(minVote.value()->periodSamples ==
                Approx(static_cast<float>(core::constants::kDetectionMinPeriodSamples)).epsilon(0.005f));

        const auto maxVote = method->estimatePeriod(maxBound.buffer.samples(), context);
        REQUIRE(maxVote);
        REQUIRE(maxVote.value().has_value());
        REQUIRE(maxVote.value()->periodSamples ==
                Approx(static_cast<float>(config.maxCycleLength)).epsilon(0.005f));
    }
}

namespace {

[[nodiscard]] double computePhaseDeviationSamples(const int boundary,
                                                  const david303ttl::wfcTTL::tests::corpus::VoicedStretch &stretch,
                                                  const double periodSamples) noexcept
{
    const double relPos = static_cast<double>(boundary - stretch.startSample);
    const double cycles = std::round(relPos / periodSamples);
    const double expectedPhasePos = cycles * periodSamples;
    return std::abs(relPos - expectedPhasePos);
}

[[nodiscard]] double distanceToExpectedBoundary(
    const int boundary, const std::vector<david303ttl::wfcTTL::tests::corpus::ExpectedCycle> &cycles)
{
    const auto next = std::lower_bound(cycles.begin(), cycles.end(), boundary,
                                      [](const auto &cycle, const int sample) {
                                          return cycle.exactStartSample < sample;
                                      });
    const auto nextBoundary = next == cycles.end()
        ? cycles.back().exactStartSample + cycles.back().exactPeriodSamples
        : next->exactStartSample;
    if (next == cycles.begin())
    {
        return std::abs(boundary - nextBoundary);
    }

    return std::min(std::abs(boundary - nextBoundary), std::abs(boundary - (next - 1)->exactStartSample));
}

}

TEST_CASE("Corpus acceptance", "[detection][corpus-acceptance]")
{
    SECTION("Corpus acceptance: periodic, glide and step signals match expected periods, phase and length in every mode")
    {
        namespace corpus = david303ttl::wfcTTL::tests::corpus;
        constexpr double kLengthToleranceRatio = 0.005;
        constexpr double kNoisyLengthToleranceRatio = 0.01;
        constexpr double kCleanPhaseToleranceSamples = 1.0;
        constexpr double kNoisyMedianPhaseToleranceSamples = 1.0;
        constexpr double kStrongSecondSubmultipleDivisor = 2.0;
        constexpr int kExpectedMinCorpusCycles = 8;

        const auto mode = GENERATE(detection::Mode::Analysis, detection::Mode::ScwLibrary, detection::Mode::AllScw);
        detection::Detector detector;
        detection::Config defaultConfig;

        const auto corpusSignals = corpus::buildDetectionCorpus();
        for (const auto &signal : corpusSignals)
        {
            const bool isGlide = signal.name.find("glide") != std::string::npos;
            const bool isStep = signal.name.find("step") != std::string::npos;
            if (!signal.isPeriodic || isGlide || isStep)
            {
                continue;
            }

            CAPTURE(signal.name, static_cast<int>(mode));
            const auto result = detector.run(signal.buffer, mode, defaultConfig);
            if (signal.voicedStretches.front().startPeriodSamples < defaultConfig.minCycleLength)
            {
                REQUIRE_FALSE(result);
                REQUIRE(result.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection);
                continue;
            }
            REQUIRE(result);
            const auto &cycles = result.value().cycles;
            REQUIRE(cycles.size() >= static_cast<size_t>(kExpectedMinCorpusCycles));
            REQUIRE(result.value().boundaries == detection::detail::collectCycleBoundaryEdges(cycles));

            const bool isNoisy = signal.name.find("noisy") != std::string::npos;
            std::vector<double> lengthRelErrors;
            lengthRelErrors.reserve(cycles.size());
            std::vector<double> phaseDeviations;
            phaseDeviations.reserve(cycles.size());

            for (size_t i = 0U; i < cycles.size(); ++i)
            {
                const auto &cycle = cycles[i];
                REQUIRE(cycle.lengthSamples >= defaultConfig.minCycleLength);
                REQUIRE(cycle.lengthSamples <= defaultConfig.maxCycleLength);
                if (i > 0U)
                {
                    REQUIRE(cycles[i - 1U].endSample <= cycle.startSample);
                }

                const corpus::VoicedStretch *enclosingStretch = nullptr;
                for (const auto &stretch : signal.voicedStretches)
                {
                    if (cycle.startSample >= stretch.startSample && cycle.endSample <= stretch.endSample)
                    {
                        enclosingStretch = &stretch;
                        break;
                    }
                }
                REQUIRE(enclosingStretch != nullptr);

                const double period = enclosingStretch->startPeriodSamples;
                const double lengthRelErr =
                    std::abs(static_cast<double>(cycle.lengthSamples) - period) / period;
                lengthRelErrors.push_back(lengthRelErr);
                REQUIRE(lengthRelErr <= (isNoisy ? kNoisyLengthToleranceRatio : kLengthToleranceRatio));

                const double phasePeriod =
                    signal.hasSubmultipleCrossings ? (period / kStrongSecondSubmultipleDivisor) : period;
                const auto startError = computePhaseDeviationSamples(cycle.startSample, *enclosingStretch, phasePeriod);
                const auto endError = computePhaseDeviationSamples(cycle.endSample, *enclosingStretch, phasePeriod);
                phaseDeviations.push_back(std::max(startError, endError));
                if (!isNoisy)
                {
                    REQUIRE(phaseDeviations.back() <= kCleanPhaseToleranceSamples);
                }
            }

            std::sort(lengthRelErrors.begin(), lengthRelErrors.end());
            std::sort(phaseDeviations.begin(), phaseDeviations.end());
            const double medianLengthError = lengthRelErrors[lengthRelErrors.size() / 2U];
            const double medianBoundaryError = phaseDeviations[phaseDeviations.size() / 2U];
            SUCCEED("Corpus accuracy " << result.value().telemetry.mode << ' ' << signal.name
                    << ": maximum boundary error " << phaseDeviations.back() << " samples, median " << medianBoundaryError
                    << "; maximum relative length error " << lengthRelErrors.back() << ", median " << medianLengthError);
            if (isNoisy)
            {
                REQUIRE(medianLengthError <= kLengthToleranceRatio);
                REQUIRE(medianBoundaryError <= kNoisyMedianPhaseToleranceSamples);
            }

            if (signal.voicedStretches.size() > 1U)
            {
                for (const auto &stretch : signal.voicedStretches)
                {
                    const bool hasCycleInStretch = std::any_of(
                        cycles.begin(), cycles.end(),
                        [&](const detection::Cycle &cycle) {
                            return cycle.startSample >= stretch.startSample && cycle.endSample <= stretch.endSample;
                        });
                    REQUIRE(hasCycleInStretch);
                }
            }
        }

        constexpr double kStrongSecondPeriodSamples = 437.0;
        const auto strongSecond = corpus::makePeriodicSignal(
            "strong_second_no_spectral", corpus::WaveformKind::HarmonicStrongSecond,
            kStrongSecondPeriodSamples, core::constants::kDefaultSampleRate);
        detection::Config noSpectral = defaultConfig;
        noSpectral.enableSpectral = false;
        const auto strongSecondResult = detector.run(strongSecond.buffer, mode, noSpectral);
        REQUIRE(strongSecondResult);
        REQUIRE(strongSecondResult.value().cycles.size() >= static_cast<size_t>(kExpectedMinCorpusCycles));
        for (const auto &cycle : strongSecondResult.value().cycles)
        {
            REQUIRE(static_cast<double>(cycle.lengthSamples) ==
                    Approx(kStrongSecondPeriodSamples).epsilon(kLengthToleranceRatio));
        }

        constexpr double kBoundaryToleranceSamples = 1.0;
        constexpr double kGlideLocalToleranceRatio = 0.02;
        constexpr double kStepLengthToleranceRatio = 0.005;
        constexpr double kEndpointPeriodMarginRatio = 0.05;
        constexpr int kExpectedMinHalfCycles = 8;


        for (const auto &signal : corpusSignals)
        {
            const bool isGlide = signal.name.find("glide") != std::string::npos;
            const bool isStep = signal.name.find("step") != std::string::npos;
            if (!isGlide && !isStep)
            {
                continue;
            }

            CAPTURE(signal.name, static_cast<int>(mode));
            const auto result = detector.run(signal.buffer, mode, defaultConfig);
            REQUIRE(result);
            const auto &cycles = result.value().cycles;
            REQUIRE(cycles.size() >= static_cast<size_t>(kExpectedMinHalfCycles * 2));
            REQUIRE_FALSE(signal.expectedCycles.empty());
            const auto &stretch = signal.voicedStretches.front();

            double maxLengthError = 0.0;
            double maxBoundaryError = 0.0;
            const auto recordErrors = [&](const detection::Cycle &cycle, const double expectedPeriod) {
                const double lengthError =
                    std::abs(static_cast<double>(cycle.lengthSamples) - expectedPeriod) / expectedPeriod;
                maxLengthError = std::max(maxLengthError, lengthError);
                maxBoundaryError = std::max({maxBoundaryError,
                                            distanceToExpectedBoundary(cycle.startSample, signal.expectedCycles),
                                            distanceToExpectedBoundary(cycle.endSample, signal.expectedCycles)});
            };
            if (isGlide)
            {
                const double totalSpan = static_cast<double>(signal.buffer.numFrames() - 1);
                const double alpha = (stretch.endPeriodSamples - stretch.startPeriodSamples) / totalSpan;
                for (const auto &cycle : cycles)
                {
                    const double midpoint =
                        0.5 * static_cast<double>(cycle.startSample + cycle.endSample);
                    const double expectedPeriod = stretch.startPeriodSamples + alpha * midpoint;
                    recordErrors(cycle, expectedPeriod);
                }
                REQUIRE(maxLengthError <= kGlideLocalToleranceRatio);
                REQUIRE(static_cast<double>(cycles.front().lengthSamples) ==
                        Approx(stretch.startPeriodSamples).epsilon(kEndpointPeriodMarginRatio));
                REQUIRE(static_cast<double>(cycles.back().lengthSamples) ==
                        Approx(stretch.endPeriodSamples).epsilon(kEndpointPeriodMarginRatio));
            }
            else
            {
                int transitionSample = -1;
                for (size_t i = 1U; i < signal.expectedCycles.size(); ++i)
                {
                    if (std::abs(signal.expectedCycles[i].exactPeriodSamples -
                                 signal.expectedCycles[i - 1U].exactPeriodSamples) > 1.0)
                    {
                        transitionSample = signal.expectedCycles[i].startSample;
                        break;
                    }
                }
                REQUIRE(transitionSample > 0);

                constexpr int kFrameHalfWidthDivisor = 2;
                const int transitionGuardMargin =
                    detection::detail::computeAnalysisFrameLength(defaultConfig) / kFrameHalfWidthDivisor;
                int firstHalfCount = 0;
                int secondHalfCount = 0;
                for (const auto &cycle : cycles)
                {
                    if (cycle.endSample <= (transitionSample - transitionGuardMargin))
                    {
                        recordErrors(cycle, stretch.startPeriodSamples);
                        ++firstHalfCount;
                    }
                    else if (cycle.startSample >= (transitionSample + transitionGuardMargin))
                    {
                        recordErrors(cycle, stretch.endPeriodSamples);
                        ++secondHalfCount;
                    }
                }
                REQUIRE(firstHalfCount >= kExpectedMinHalfCycles);
                REQUIRE(secondHalfCount >= kExpectedMinHalfCycles);
                REQUIRE(maxLengthError <= kStepLengthToleranceRatio);
            }
            SUCCEED("Corpus accuracy " << result.value().telemetry.mode << ' ' << signal.name
                    << ": maximum boundary error " << maxBoundaryError << " samples; maximum relative length error "
                    << maxLengthError);
            REQUIRE(maxBoundaryError <= kBoundaryToleranceSamples);
        }
    }

    SECTION("Corpus acceptance: a cycle contains one period within the configured range")
    {
        namespace corpus = david303ttl::wfcTTL::tests::corpus;
        constexpr int kShortPeriodSamples = 120;
        constexpr int kInRangePeriodSamples = 437;
        constexpr int kTestSamples = 48000;
        constexpr int kMinCycleLength = 200;
        constexpr int kMaxCycleLength = 600;

        detection::Detector detector;
        detection::Config config;
        config.minCycleLength = kMinCycleLength;
        config.maxCycleLength = kMaxCycleLength;
        detection::ValidationDiagnostics diagnostics;

        SECTION("A 120-sample tone is skipped at 200 to 600 samples")
        {
            const auto signal = corpus::makePeriodicSignal(
                "short_period", corpus::WaveformKind::Sine, kShortPeriodSamples, kTestSamples);
            const auto result = detector.run(signal.buffer, detection::Mode::Analysis, config, &diagnostics);
            REQUIRE_FALSE(result);
            CHECK(result.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection);
            CHECK(diagnostics.voicedFrameCount > 0);
            CHECK(diagnostics.skippedPeriodsOutsideRangeCount > 0);
            CHECK(diagnostics.acceptedCycleCount == 0);
        }

        SECTION("A period on either length limit is included")
        {
            const auto signal = corpus::makePeriodicSignal(
                "period_on_limit", corpus::WaveformKind::Sine, kShortPeriodSamples, kTestSamples);
            const bool atMinimum = GENERATE(true, false);
            CAPTURE(atMinimum);
            config.minCycleLength = atMinimum ? kShortPeriodSamples : core::constants::kDefaultMinCycleLength;
            config.maxCycleLength = atMinimum ? kMaxCycleLength : kShortPeriodSamples;
            const auto result = detector.run(signal.buffer, detection::Mode::Analysis, config);
            REQUIRE(result);
            REQUIRE(result.value().cycles.size() >= static_cast<size_t>(core::constants::kMinValidCyclesForExport));
            for (const auto &cycle : result.value().cycles)
            {
                CHECK(cycle.lengthSamples == kShortPeriodSamples);
            }
        }

        SECTION("Detection resumes when the source changes to an in-range period")
        {
            const auto signal = corpus::makeStepSignal(
                "in_range_step", corpus::WaveformKind::Sine, kShortPeriodSamples, kInRangePeriodSamples, kTestSamples);
            const auto result = detector.run(signal.buffer, detection::Mode::Analysis, config, &diagnostics);
            REQUIRE(result);
            CHECK(diagnostics.skippedPeriodsOutsideRangeCount > 0);
            REQUIRE(result.value().cycles.size() >= static_cast<size_t>(core::constants::kMinValidCyclesForExport));
            const int frameHalf = detection::detail::computeAnalysisFrameLength(config) / 2;
            const int transition = signal.buffer.numFrames() / 2;
            for (const auto &cycle : result.value().cycles)
            {
                CHECK(cycle.startSample >= transition - frameHalf);
                if (cycle.startSample >= transition + frameHalf)
                {
                    CHECK(cycle.lengthSamples == Approx(kInRangePeriodSamples).margin(1));
                }
            }
        }
    }

    SECTION("Corpus acceptance: white noise has no voiced frames and voiced frames shrink as the consensus threshold rises")
    {
        namespace corpus = david303ttl::wfcTTL::tests::corpus;
        const auto noise =
            corpus::makeWhiteNoiseSignal("white_noise_acceptance", core::constants::kDefaultSampleRate);
        detection::Detector detector;
        detection::Config config;
        detection::ValidationDiagnostics diagnostics;

        const auto result = detector.run(noise.buffer, detection::Mode::Analysis, config, &diagnostics);
        REQUIRE_FALSE(result);
        REQUIRE(result.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection);
        REQUIRE(diagnostics.voicedFrameCount == 0);

        namespace corpus = david303ttl::wfcTTL::tests::corpus;
        constexpr std::array<float, 5> kThresholds{0.0f, 0.25f, 0.5f, 0.75f, 1.0f};

        std::vector<std::unique_ptr<detection::IDetectionMethod>> methods;
        methods.push_back(std::make_unique<detection::ZeroCrossingMethodAdapter>(detection::ZeroCrossingDetector{}));
        methods.push_back(std::make_unique<detection::AutocorrelationMethodAdapter>(detection::AutocorrelationDetector{}));
        methods.push_back(std::make_unique<detection::SpectralMethodAdapter>(detection::SpectralDetector{}));

        const detection::Config baseConfig;
        for (const auto &signal : corpus::buildDetectionCorpus())
        {
            INFO("Monotonic threshold check on: " << signal.name);
            const auto mono = signal.buffer.getMono();
            REQUIRE(mono);
            const auto prepResult = detection::pipeline_stages::prepareDetection(mono.value(), baseConfig);
            REQUIRE(prepResult);
            const auto &prep = prepResult.value();
            const auto analysisSpan =
                std::span<const float>(prep.analysisSignal.data(), prep.analysisSignal.size());
            const auto votes = detection::pipeline_stages::analyzeFrameVotes(
                analysisSpan, prep.activeRegions, baseConfig, signal.buffer.sampleRate(), methods);
            REQUIRE(votes);

            std::vector<int> prevVoicedCenters;
            bool hasPrevious = false;
            for (const float threshold : kThresholds)
            {
                detection::Config cfg = baseConfig;
                cfg.consensusThreshold = threshold;
                const auto consensusResult = detection::pipeline::buildPeriodConsensus(votes.value(), cfg);
                REQUIRE(consensusResult);
                const auto &consensus = consensusResult.value();

                std::vector<int> currentCenters;
                for (const auto &regionRuns : consensus.runsByRegion)
                {
                    for (const auto &run : regionRuns)
                    {
                        for (const auto &local : run.periods)
                        {
                            currentCenters.push_back(local.centerSample);
                        }
                    }
                }

                if (hasPrevious)
                {
                    for (const int center : currentCenters)
                    {
                        REQUIRE(std::binary_search(prevVoicedCenters.begin(), prevVoicedCenters.end(), center));
                    }
                }
                prevVoicedCenters = std::move(currentCenters);
                hasPrevious = true;
            }
        }

        constexpr double kSteadyThresholdPeriodSamples = 437.0;
        const auto steadySine = corpus::makePeriodicSignal(
            "thresh_sine", corpus::WaveformKind::Sine, kSteadyThresholdPeriodSamples,
            core::constants::kDefaultSampleRate);
        size_t prevCycleCount = std::numeric_limits<size_t>::max();
        for (const float threshold : kThresholds)
        {
            detection::Config cfg = baseConfig;
            cfg.consensusThreshold = threshold;
            const auto steadyResult = detector.run(steadySine.buffer, detection::Mode::Analysis, cfg);
            const size_t count = steadyResult ? steadyResult.value().cycles.size() : 0U;
            REQUIRE(count <= prevCycleCount);
            prevCycleCount = count;
        }
    }
}

TEST_CASE("Detection stages poll cancellation", "[detection][cancellation]")
{
    constexpr size_t kLargePreparationSamples = 131072U;
    std::vector<float> longSignal(kLargePreparationSamples, 0.25f);
    detection::Config config;

    int preparationChecks = 0;
    const auto preparation = detection::pipeline_stages::prepareDetection(
        longSignal, config, [&preparationChecks]() { return ++preparationChecks >= 2; });
    REQUIRE_FALSE(preparation);
    REQUIRE(preparation.error().code == core::ErrorCode::OperationCancelled);
    CHECK(preparationChecks == 2);

    detection::detail::RegionFrameVotes region;
    region.frames.resize(4U);
    std::vector<detection::detail::RegionFrameVotes> regionFrames;
    regionFrames.push_back(std::move(region));
    int consensusChecks = 0;
    const auto consensus = detection::pipeline::buildPeriodConsensus(
        regionFrames, config, [&consensusChecks]() { return ++consensusChecks >= 2; });
    REQUIRE_FALSE(consensus);
    REQUIRE(consensus.error().code == core::ErrorCode::OperationCancelled);
    CHECK(consensusChecks == 2);

    int anchorChecks = 0;
    config.zcMode = detection::ZeroCrossingMode::Pos;
    const auto anchors = detection::detail::findConfiguredZeroCrossings(
        longSignal, config, [&anchorChecks]() { return ++anchorChecks >= 2; });
    REQUIRE_FALSE(anchors);
    REQUIRE(anchors.error().code == core::ErrorCode::OperationCancelled);
    CHECK(anchorChecks == 2);

    int walkChecks = 0;
    const std::vector<std::vector<detection::detail::VoicedRun>> runs(1U);
    const std::vector<std::vector<int>> anchorRegions(1U);
    const auto walk = detection::pipeline::walkVoicedRunBoundaries(
        runs, anchorRegions, config, [&walkChecks]() { return ++walkChecks >= 2; });
    REQUIRE_FALSE(walk);
    REQUIRE(walk.error().code == core::ErrorCode::OperationCancelled);
    CHECK(walkChecks == 2);

    const std::vector<float> cycleSamples(static_cast<size_t>(config.maxCycleLength), 0.25f);
    const std::array<detection::pipeline_stages::CycleSpan, 2> spans{{{0, config.maxCycleLength},
                                                                     {0, config.maxCycleLength}}};
    std::atomic<int> validationChecks{0};
    const auto validation = detection::pipeline::validateCycles(
        cycleSamples, spans, kTestSampleRate, config, nullptr,
        [&validationChecks]() { return validationChecks.fetch_add(1, std::memory_order_relaxed) + 1 >= 2; });
    REQUIRE_FALSE(validation);
    REQUIRE(validation.error().code == core::ErrorCode::OperationCancelled);
    CHECK(validationChecks.load(std::memory_order_relaxed) >= 2);

    auto input = makeMonoBuffer(makeSine(kSinePeriodSamples, kNoisyFixtureCycles));
    config = detection::Config{};
    config.minCycleLength = kDetectionMinCycleLength;
    config.maxCycleLength = kDetectionMaxCycleLength;
    const auto mono = input.getMono();
    REQUIRE(mono);
    const auto methodPreparation = detection::pipeline_stages::prepareDetection(mono.value(), config);
    REQUIRE(methodPreparation);

    std::vector<std::unique_ptr<detection::IDetectionMethod>> methods;
    methods.push_back(std::make_unique<detection::ZeroCrossingMethodAdapter>(detection::ZeroCrossingDetector{}));
    methods.push_back(std::make_unique<detection::AutocorrelationMethodAdapter>(detection::AutocorrelationDetector{}));
    methods.push_back(std::make_unique<detection::SpectralMethodAdapter>(detection::SpectralDetector{}));

    const detection::detail::ScopedDetectorParallelOverride forceSequential(false);
    int cancelChecks = 0;
    const auto analysisSpan = std::span<const float>(methodPreparation.value().analysisSignal);
    const auto votes = detection::pipeline_stages::analyzeFrameVotes(
        analysisSpan, methodPreparation.value().activeRegions, config, input.sampleRate(), methods,
        [&cancelChecks]() { return ++cancelChecks >= 4; });
    REQUIRE_FALSE(votes);
    REQUIRE(votes.error().code == core::ErrorCode::OperationCancelled);
    CHECK(cancelChecks == 4);
}
