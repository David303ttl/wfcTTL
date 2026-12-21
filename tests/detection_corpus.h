// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_TESTS_DETECTION_CORPUS_H
#define DAVID303TTL_WFCTTL_TESTS_DETECTION_CORPUS_H

#include <cstdint>
#include <string>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"

namespace david303ttl::wfcTTL::tests::corpus {

struct ExpectedCycle
{
    int startSample{0};
    int lengthSamples{0};
    double exactStartSample{0.0};
    double exactPeriodSamples{0.0};
};

struct VoicedStretch
{
    int startSample{0};
    int endSample{0};
    double startPeriodSamples{0.0};
    double endPeriodSamples{0.0};
};

enum class WaveformKind
{
    Sine,
    Harmonic,
    HarmonicStrongSecond
};

struct VariantOptions
{
    float amplitude{0.8f};
    float endAmplitude{0.8f};
    float dcOffset{0.0f};
    float noiseAmplitude{0.0f};
    uint32_t noiseSeed{101U};
    int silenceGapSamples{0};
};

struct CorpusSignal
{
    std::string name;
    core::AudioBuffer buffer;
    std::vector<ExpectedCycle> expectedCycles;
    std::vector<VoicedStretch> voicedStretches;
    bool isPeriodic{true};
    bool hasSubmultipleCrossings{false};
};

[[nodiscard]] CorpusSignal makePeriodicSignal(std::string name, WaveformKind waveform, double periodSamples,
                                              int numSamples, const VariantOptions &options = {},
                                              int sampleRate = core::constants::kDefaultSampleRate);

[[nodiscard]] CorpusSignal makeGlideSignal(std::string name, WaveformKind waveform, double startPeriodSamples,
                                           double endPeriodSamples, int numSamples,
                                           const VariantOptions &options = {},
                                           int sampleRate = core::constants::kDefaultSampleRate);

[[nodiscard]] CorpusSignal makeStepSignal(std::string name, WaveformKind waveform, double periodASamples,
                                          double periodBSamples, int numSamples,
                                          const VariantOptions &options = {},
                                          int sampleRate = core::constants::kDefaultSampleRate);

[[nodiscard]] CorpusSignal makeWhiteNoiseSignal(std::string name, int numSamples, float amplitude = 0.25f,
                                                uint32_t seed = 505U,
                                                int sampleRate = core::constants::kDefaultSampleRate);

[[nodiscard]] std::vector<CorpusSignal> buildDetectionCorpus();

}

#endif
