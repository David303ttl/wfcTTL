// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection_corpus.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <stdexcept>
#include <utility>

#include "test_utils.h"

namespace david303ttl::wfcTTL::tests::corpus {
namespace {

constexpr int kDefaultCorpusSamples = 24000;
constexpr int kDefaultStepSamples = 64000;
constexpr int kDefaultSilenceGapSamples = 4800;
constexpr int kMaxHarmonicCount = 6;
constexpr double kNyquistGuardRatio = 0.45;
constexpr double kTwoPiDouble = 6.28318530717958647692;
constexpr float kVariantNoiseAmplitude = 0.02f;
constexpr float kVariantDcOffset = 0.25f;
constexpr float kVariantRampStartAmplitude = 0.25f;
constexpr float kVariantRampEndAmplitude = 0.9f;
constexpr float kNoiseTestAmplitude = 0.25f;

constexpr std::array<double, 4> kStrongSecondHarmonicWeights{0.45, 0.70, 0.35, 0.20};

double evaluateHarmonicSeries(const WaveformKind waveform, const double cyclePhase,
                              const double localPeriodSamples)
{
    const double maxHarmonic = std::max(1.0, std::floor(kNyquistGuardRatio * localPeriodSamples));
    const double phaseRadians = kTwoPiDouble * cyclePhase;

    if (waveform == WaveformKind::Sine)
    {
        return std::sin(phaseRadians);
    }

    if (waveform == WaveformKind::Harmonic)
    {
        const int harmonicLimit = std::min(kMaxHarmonicCount, static_cast<int>(maxHarmonic));
        double sum = 0.0;
        for (int harmonic = 1; harmonic <= harmonicLimit; ++harmonic)
        {
            sum += std::sin(static_cast<double>(harmonic) * phaseRadians) / static_cast<double>(harmonic);
        }
        constexpr double kSixHarmonicPeakEstimate = 1.85;
        return sum / kSixHarmonicPeakEstimate;
    }

    const int harmonicLimit =
        std::min(static_cast<int>(kStrongSecondHarmonicWeights.size()), static_cast<int>(maxHarmonic));
    double sum = 0.0;
    for (int harmonic = 1; harmonic <= harmonicLimit; ++harmonic)
    {
        sum += kStrongSecondHarmonicWeights[static_cast<std::size_t>(harmonic - 1)] *
               std::sin(static_cast<double>(harmonic) * phaseRadians);
    }
    constexpr double kStrongSecondPeakEstimate = 1.40;
    return sum / kStrongSecondPeakEstimate;
}

std::vector<float> synthesizeConstantStretch(const WaveformKind waveform, const double periodSamples,
                                             const int stretchSamples)
{
    const double roundedPeriod = std::round(periodSamples);
    if (waveform == WaveformKind::Sine && std::abs(periodSamples - roundedPeriod) < 1.0e-9 &&
        roundedPeriod >= 1.0)
    {
        const int intPeriod = static_cast<int>(roundedPeriod);
        const int cyclesNeeded = (stretchSamples + intPeriod - 1) / intPeriod;
        auto full = wfcttl::tests::makeSine(intPeriod, cyclesNeeded, 1.0f);
        full.resize(static_cast<std::size_t>(stretchSamples));
        return full;
    }

    std::vector<float> out(static_cast<std::size_t>(stretchSamples), 0.0f);
    for (int i = 0; i < stretchSamples; ++i)
    {
        const double cyclePhase = static_cast<double>(i) / periodSamples;
        out[static_cast<std::size_t>(i)] =
            static_cast<float>(evaluateHarmonicSeries(waveform, cyclePhase, periodSamples));
    }
    return out;
}

void appendExpectedConstantCycles(const int stretchStart, const int stretchEnd, const double periodSamples,
                                  std::vector<ExpectedCycle> &outCycles)
{
    int cycleIndex = 0;
    while (true)
    {
        const double exactStart = static_cast<double>(stretchStart) + static_cast<double>(cycleIndex) * periodSamples;
        const double exactNext =
            static_cast<double>(stretchStart) + static_cast<double>(cycleIndex + 1) * periodSamples;
        const int startSample = static_cast<int>(std::llround(exactStart));
        const int nextSample = static_cast<int>(std::llround(exactNext));
        if (nextSample > stretchEnd)
        {
            break;
        }
        outCycles.push_back(ExpectedCycle{startSample, nextSample - startSample, exactStart, periodSamples});
        ++cycleIndex;
    }
}

void applyGainDcAndNoise(std::vector<float> &samples, const std::vector<VoicedStretch> &stretches,
                         const VariantOptions &options)
{
    const int totalSamples = static_cast<int>(samples.size());
    const bool hasRamp = std::abs(options.endAmplitude - options.amplitude) > 1.0e-7f;

    std::mt19937 rng(options.noiseSeed);
    std::uniform_real_distribution<float> noiseDist(-options.noiseAmplitude, options.noiseAmplitude);

    for (const auto &stretch : stretches)
    {
        for (int i = stretch.startSample; i < stretch.endSample && i < totalSamples; ++i)
        {
            float gain = options.amplitude;
            if (hasRamp && totalSamples > 1)
            {
                const float t = static_cast<float>(i) / static_cast<float>(totalSamples - 1);
                gain = options.amplitude + (options.endAmplitude - options.amplitude) * t;
            }
            float sample = samples[static_cast<std::size_t>(i)] * gain + options.dcOffset;
            if (options.noiseAmplitude > 0.0f)
            {
                sample += noiseDist(rng);
            }
            samples[static_cast<std::size_t>(i)] = sample;
        }
    }
}

}

CorpusSignal makePeriodicSignal(std::string name, const WaveformKind waveform, const double periodSamples,
                                const int numSamples, const VariantOptions &options, const int sampleRate)
{
    if (periodSamples <= 1.0 || numSamples <= 0 || options.silenceGapSamples < 0 ||
        options.silenceGapSamples >= numSamples)
    {
        throw std::invalid_argument("Invalid periodic corpus parameters");
    }

    std::vector<float> samples(static_cast<std::size_t>(numSamples), 0.0f);
    std::vector<ExpectedCycle> expectedCycles;
    std::vector<VoicedStretch> stretches;

    if (options.silenceGapSamples == 0)
    {
        auto stretchSamples = synthesizeConstantStretch(waveform, periodSamples, numSamples);
        std::copy(stretchSamples.begin(), stretchSamples.end(), samples.begin());
        stretches.push_back(VoicedStretch{0, numSamples, periodSamples, periodSamples});
        appendExpectedConstantCycles(0, numSamples, periodSamples, expectedCycles);
    }
    else
    {
        const int voicedTotal = numSamples - options.silenceGapSamples;
        const int firstStretchLen = voicedTotal / 2;
        const int secondStretchStart = firstStretchLen + options.silenceGapSamples;
        const int secondStretchLen = numSamples - secondStretchStart;

        auto first = synthesizeConstantStretch(waveform, periodSamples, firstStretchLen);
        auto second = synthesizeConstantStretch(waveform, periodSamples, secondStretchLen);
        std::copy(first.begin(), first.end(), samples.begin());
        std::copy(second.begin(), second.end(), samples.begin() + secondStretchStart);

        stretches.push_back(VoicedStretch{0, firstStretchLen, periodSamples, periodSamples});
        stretches.push_back(VoicedStretch{secondStretchStart, numSamples, periodSamples, periodSamples});
        appendExpectedConstantCycles(0, firstStretchLen, periodSamples, expectedCycles);
        appendExpectedConstantCycles(secondStretchStart, numSamples, periodSamples, expectedCycles);
    }

    applyGainDcAndNoise(samples, stretches, options);

    return CorpusSignal{std::move(name),
                        wfcttl::tests::makeMonoBuffer(samples, sampleRate),
                        std::move(expectedCycles),
                        std::move(stretches),
                        true,
                        waveform == WaveformKind::HarmonicStrongSecond};
}

CorpusSignal makeGlideSignal(std::string name, const WaveformKind waveform, const double startPeriodSamples,
                             const double endPeriodSamples, const int numSamples, const VariantOptions &options,
                             const int sampleRate)
{
    if (startPeriodSamples <= 1.0 || endPeriodSamples <= 1.0 || numSamples <= 1)
    {
        throw std::invalid_argument("Invalid glide corpus parameters");
    }

    if (std::abs(endPeriodSamples - startPeriodSamples) < 1.0e-9)
    {
        return makePeriodicSignal(std::move(name), waveform, startPeriodSamples, numSamples, options, sampleRate);
    }

    const double alpha = (endPeriodSamples - startPeriodSamples) / static_cast<double>(numSamples - 1);
    std::vector<float> samples(static_cast<std::size_t>(numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i)
    {
        const double localPeriod = startPeriodSamples + alpha * static_cast<double>(i);
        const double cyclePhase = std::log(localPeriod / startPeriodSamples) / alpha;
        samples[static_cast<std::size_t>(i)] =
            static_cast<float>(evaluateHarmonicSeries(waveform, cyclePhase, localPeriod));
    }

    std::vector<ExpectedCycle> expectedCycles;
    int cycleIndex = 0;
    while (true)
    {
        const double exactStart = (startPeriodSamples / alpha) * (std::exp(alpha * static_cast<double>(cycleIndex)) - 1.0);
        const double exactNext =
            (startPeriodSamples / alpha) * (std::exp(alpha * static_cast<double>(cycleIndex + 1)) - 1.0);
        const int startSample = static_cast<int>(std::llround(exactStart));
        const int nextSample = static_cast<int>(std::llround(exactNext));
        if (nextSample > numSamples)
        {
            break;
        }
        expectedCycles.push_back(
            ExpectedCycle{startSample, nextSample - startSample, exactStart, exactNext - exactStart});
        ++cycleIndex;
    }

    std::vector<VoicedStretch> stretches{
        VoicedStretch{0, numSamples, startPeriodSamples, endPeriodSamples}};
    applyGainDcAndNoise(samples, stretches, options);

    return CorpusSignal{std::move(name),
                        wfcttl::tests::makeMonoBuffer(samples, sampleRate),
                        std::move(expectedCycles),
                        std::move(stretches),
                        true,
                        waveform == WaveformKind::HarmonicStrongSecond};
}

CorpusSignal makeStepSignal(std::string name, const WaveformKind waveform, const double periodASamples,
                            const double periodBSamples, const int numSamples, const VariantOptions &options,
                            const int sampleRate)
{
    if (periodASamples <= 1.0 || periodBSamples <= 1.0 || numSamples <= 2)
    {
        throw std::invalid_argument("Invalid step corpus parameters");
    }

    const int cyclesInFirstHalf = std::max(1, static_cast<int>(std::floor((0.5 * static_cast<double>(numSamples)) / periodASamples)));
    const double exactStepSample = static_cast<double>(cyclesInFirstHalf) * periodASamples;

    std::vector<float> samples(static_cast<std::size_t>(numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i)
    {
        const double samplePos = static_cast<double>(i);
        if (samplePos < exactStepSample)
        {
            const double cyclePhase = samplePos / periodASamples;
            samples[static_cast<std::size_t>(i)] =
                static_cast<float>(evaluateHarmonicSeries(waveform, cyclePhase, periodASamples));
        }
        else
        {
            const double cyclePhase =
                static_cast<double>(cyclesInFirstHalf) + (samplePos - exactStepSample) / periodBSamples;
            samples[static_cast<std::size_t>(i)] =
                static_cast<float>(evaluateHarmonicSeries(waveform, cyclePhase, periodBSamples));
        }
    }

    std::vector<ExpectedCycle> expectedCycles;
    for (int cycleIndex = 0; cycleIndex < cyclesInFirstHalf; ++cycleIndex)
    {
        const double exactStart = static_cast<double>(cycleIndex) * periodASamples;
        const double exactNext = static_cast<double>(cycleIndex + 1) * periodASamples;
        const int startSample = static_cast<int>(std::llround(exactStart));
        const int nextSample = static_cast<int>(std::llround(exactNext));
        if (nextSample > numSamples)
        {
            break;
        }
        expectedCycles.push_back(
            ExpectedCycle{startSample, nextSample - startSample, exactStart, periodASamples});
    }

    int secondIndex = 0;
    while (true)
    {
        const double exactStart = exactStepSample + static_cast<double>(secondIndex) * periodBSamples;
        const double exactNext = exactStepSample + static_cast<double>(secondIndex + 1) * periodBSamples;
        const int startSample = static_cast<int>(std::llround(exactStart));
        const int nextSample = static_cast<int>(std::llround(exactNext));
        if (nextSample > numSamples)
        {
            break;
        }
        expectedCycles.push_back(
            ExpectedCycle{startSample, nextSample - startSample, exactStart, periodBSamples});
        ++secondIndex;
    }

    std::vector<VoicedStretch> stretches{
        VoicedStretch{0, numSamples, periodASamples, periodBSamples}};
    applyGainDcAndNoise(samples, stretches, options);

    return CorpusSignal{std::move(name),
                        wfcttl::tests::makeMonoBuffer(samples, sampleRate),
                        std::move(expectedCycles),
                        std::move(stretches),
                        true,
                        waveform == WaveformKind::HarmonicStrongSecond};
}

CorpusSignal makeWhiteNoiseSignal(std::string name, const int numSamples, const float amplitude,
                                  const uint32_t seed, const int sampleRate)
{
    if (numSamples <= 0 || amplitude <= 0.0f)
    {
        throw std::invalid_argument("Invalid white noise corpus parameters");
    }

    std::vector<float> samples(static_cast<std::size_t>(numSamples), 0.0f);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist(-amplitude, amplitude);
    for (auto &sample : samples)
    {
        sample = dist(rng);
    }

    return CorpusSignal{std::move(name),
                        wfcttl::tests::makeMonoBuffer(samples, sampleRate),
                        {},
                        {},
                        false,
                        false};
}

std::vector<CorpusSignal> buildDetectionCorpus()
{
    std::vector<CorpusSignal> corpus;

    corpus.push_back(makePeriodicSignal("sine_437", WaveformKind::Sine, 437.0, kDefaultCorpusSamples));
    corpus.push_back(makePeriodicSignal("sine_437_4", WaveformKind::Sine, 437.4, kDefaultCorpusSamples));
    corpus.push_back(makePeriodicSignal("sine_33_5", WaveformKind::Sine, 33.5, kDefaultCorpusSamples));
    corpus.push_back(makePeriodicSignal("harmonic_437", WaveformKind::Harmonic, 437.0, kDefaultCorpusSamples));
    corpus.push_back(makePeriodicSignal("harmonic_437_4", WaveformKind::Harmonic, 437.4, kDefaultCorpusSamples));
    corpus.push_back(makePeriodicSignal("harmonic_strong_second_437", WaveformKind::HarmonicStrongSecond,
                                        437.0, kDefaultCorpusSamples));

    VariantOptions noisyOpts;
    noisyOpts.noiseAmplitude = kVariantNoiseAmplitude;
    noisyOpts.noiseSeed = 202U;
    corpus.push_back(makePeriodicSignal("sine_437_4_noisy", WaveformKind::Sine, 437.4,
                                        kDefaultCorpusSamples, noisyOpts));

    VariantOptions dcOpts;
    dcOpts.dcOffset = kVariantDcOffset;
    corpus.push_back(makePeriodicSignal("sine_437_dc", WaveformKind::Sine, 437.0,
                                        kDefaultCorpusSamples, dcOpts));

    VariantOptions rampOpts;
    rampOpts.amplitude = kVariantRampStartAmplitude;
    rampOpts.endAmplitude = kVariantRampEndAmplitude;
    corpus.push_back(makePeriodicSignal("harmonic_437_ramp", WaveformKind::Harmonic, 437.0,
                                        kDefaultCorpusSamples, rampOpts));

    VariantOptions gapOpts;
    gapOpts.silenceGapSamples = kDefaultSilenceGapSamples;
    corpus.push_back(makePeriodicSignal("sine_437_gap", WaveformKind::Sine, 437.0,
                                        kDefaultCorpusSamples + kDefaultSilenceGapSamples, gapOpts));

    corpus.push_back(makeGlideSignal("sine_glide_437_to_220", WaveformKind::Sine, 437.0, 220.0,
                                     kDefaultStepSamples));
    corpus.push_back(makeStepSignal("sine_step_437_to_192", WaveformKind::Sine, 437.0, 192.0,
                                    kDefaultStepSamples));
    corpus.push_back(makeWhiteNoiseSignal("white_noise", kDefaultCorpusSamples, kNoiseTestAmplitude));

    return corpus;
}

}
