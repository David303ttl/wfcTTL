// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "core/constants.h"
#include "core/error.h"
#include "detection/detector.h"
#include "detection_corpus.h"
#include "ui/helpers/path_helpers.h"
#include "ui/operations/analyze_operation.h"
#include "wav_test_utils.h"

namespace operations = david303ttl::wfcTTL::ui::operations;
namespace ui_helpers = david303ttl::wfcTTL::ui::helpers;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace detection = david303ttl::wfcTTL::detection;
namespace io = david303ttl::wfcTTL::io;
namespace core = david303ttl::wfcTTL::core;
namespace ui = david303ttl::wfcTTL::ui;
namespace corpus = david303ttl::wfcTTL::tests::corpus;

namespace {

constexpr uint64_t kDiagnosticRunToken = 1U;
constexpr double kTestSineFrequencyHz = 220.0;
constexpr int kCorpusSampleRate = core::constants::kDefaultSampleRate;
constexpr int kCorpusOneSecondSamples = core::constants::kDefaultSampleRate;
constexpr int kDiagTotalFrames = 12;
constexpr int kDiagVoicedFrames = 10;
constexpr int kDiagCandidateCycles = 20;
constexpr int kDiagRejectedOffsetCount = 18;
constexpr int kDiagAcceptedOffsetCount = 2;
constexpr int kDiagUniformBatchCount = 10;
constexpr int kDiagSmallBatchCount = 5;
constexpr double kShortPeriodSamples = 120.0;
constexpr int kRangeMinCycleLength = 200;
constexpr int kRangeMaxCycleLength = 600;
constexpr double kLowRmsPeriodSamples = 110.0;
constexpr float kLowRmsAmplitude = 0.08f;
constexpr float kHighMinCycleRms = 0.15f;
constexpr double kBoundaryOffsetPeriodSamples = 64.0;
constexpr float kBoundaryOffsetAmplitude = 0.9f;
constexpr float kBoundaryOffsetDc = 0.25f;
constexpr float kTightMaxBoundaryOffset = 0.005f;
constexpr double kInsufficientAcceptedPeriodSamples = 1500.0;
constexpr int kInsufficientAcceptedSamples = 12480;

bool writeAudioBufferWavFile(const std::filesystem::path& path, const core::AudioBuffer& buffer)
{
    const auto mono = buffer.getMono();
    if (!mono)
    {
        return false;
    }
    return wfcttl::tests::writeWavSamples(path, buffer.sampleRate(), mono.value());
}

bool writeSineWavFile(const std::filesystem::path& path, const int sampleRate, const int seconds)
{
    if (sampleRate <= 0 || seconds <= 0)
    {
        return false;
    }

    const auto signal = corpus::makePeriodicSignal(
        "decode_window_sine", corpus::WaveformKind::Sine,
        static_cast<double>(sampleRate) / kTestSineFrequencyHz,
        sampleRate * seconds, {}, sampleRate);
    return writeAudioBufferWavFile(path, signal.buffer);
}

operations::AnalyzeOperationResult runAnalyzeSync(const std::filesystem::path& wavPath,
                                                  const ui::RuntimeSettingsSnapshot& settings)
{
    std::promise<operations::AnalyzeOperationResult> promise;
    auto future = promise.get_future();
    operations::AnalyzeOperation::Context context{
        .runToken = kDiagnosticRunToken,
        .sourcePath = wavPath,
        .analysisWindow = std::nullopt,
        .processingSampleRate = kCorpusSampleRate,
        .settingsSnapshot = settings,
        .onComplete = [&promise](const operations::AnalyzeOperationResult& result) { promise.set_value(result); },
    };
    auto operation = std::make_shared<operations::AnalyzeOperation>(std::move(context));
    operation->start();
    return future.get();
}

}

TEST_CASE("AnalyzeOperation decode window and failure diagnostics", "[ui][analyze][decode-window][detection][diagnostics]")
{
    SECTION("Decode windows convert analysis-rate bounds to the source rate, including non-ASCII paths")
    {
        constexpr int kSourceRate = 44100;
        constexpr auto kProcessingRate = core::constants::kDefaultSampleRate;
        const auto wavPath = wfcttl::tests::uniqueTempRoot("analyze_decode_window") / "analyze_decode_window_44k.wav";
        const auto unicodeWavPath =
            wfcttl::tests::uniqueNonAsciiTempRoot("analyze_decode_window") / L"pr\u00f3bka_44k.wav";
        REQUIRE(writeSineWavFile(wavPath, kSourceRate, 4));
        REQUIRE(writeSineWavFile(unicodeWavPath, kSourceRate, 4));

        struct WindowCase
        {
            std::filesystem::path path;
            std::optional<pipeline::AnalysisWindow> window;
            int windowRate;
            std::int64_t expectedStart;
            double expectedSeconds;
        };
        const WindowCase cases[] = {
            {wavPath, pipeline::AnalysisWindow{kProcessingRate, kProcessingRate * 2LL}, kProcessingRate, kSourceRate, 1.0},
            {wavPath, pipeline::AnalysisWindow{kSourceRate, kSourceRate * 2LL}, kSourceRate, kSourceRate, 1.0},
            {wavPath, std::nullopt, kProcessingRate, 0, io::DecodePolicy::kUnlimitedDurationSeconds},
            {unicodeWavPath, pipeline::AnalysisWindow{kProcessingRate, kProcessingRate * 2LL}, kProcessingRate,
             kSourceRate, 1.0}};
        for (const auto &windowCase : cases)
        {
            const auto decodeWindow =
                operations::detail::buildAnalyzeDecodeWindow(windowCase.path, windowCase.window, windowCase.windowRate);
            REQUIRE(decodeWindow);
            REQUIRE(decodeWindow.value().startSample == windowCase.expectedStart);
            REQUIRE(decodeWindow.value().maxDurationSeconds == Approx(windowCase.expectedSeconds));
        }

        const auto empty =
            operations::detail::buildAnalyzeDecodeWindow(wavPath, pipeline::AnalysisWindow{1000, 1000}, kProcessingRate);
        REQUIRE_FALSE(empty);
        REQUIRE(empty.error().code == core::ErrorCode::InvalidAudio);
    }

    SECTION("Every NotEnoughCycles cause is classified, formatted and reported by AnalyzeOperation")
    {
        using Cause = detection::NotEnoughCyclesCause;
        const detection::Config config{};
        const auto diagnostics = [](const int total, const int voiced, const int potential) {
            detection::ValidationDiagnostics result{};
            result.totalFrameCount = total;
            result.voicedFrameCount = voiced;
            result.potentialCycleCount = potential;
            return result;
        };
        auto noVoiced = diagnostics(kDiagTotalFrames, 0, 0);
        auto periodOutsideRange = diagnostics(kDiagTotalFrames, kDiagVoicedFrames, 0);
        periodOutsideRange.skippedPeriodsOutsideRangeCount = kDiagCandidateCycles;
        auto lowRms = diagnostics(kDiagTotalFrames, kDiagVoicedFrames, kDiagCandidateCycles);
        lowRms.rejectedLowRmsCount = kDiagCandidateCycles;
        auto boundaryOffset = diagnostics(kDiagTotalFrames, kDiagVoicedFrames, kDiagCandidateCycles);
        boundaryOffset.rejectedBoundaryOffsetCount = kDiagRejectedOffsetCount;
        boundaryOffset.acceptedCycleCount = kDiagAcceptedOffsetCount;
        auto outOfRange = diagnostics(0, 0, kDiagUniformBatchCount);
        outOfRange.rejectedOutOfRangeCount = kDiagUniformBatchCount;
        auto spectralError = diagnostics(0, 0, kDiagUniformBatchCount);
        spectralError.rejectedSpectralErrorCount = kDiagUniformBatchCount;
        auto tooFewAccepted = diagnostics(0, 0, kDiagSmallBatchCount);
        tooFewAccepted.acceptedCycleCount = kDiagSmallBatchCount;
        const std::tuple<detection::ValidationDiagnostics, Cause, const char *> classified[] = {
            {noVoiced, Cause::NoVoicedFrames, "no voiced frames"},
            {periodOutsideRange, Cause::PeriodOutsideCycleLengthRange, "Too few single periods within"},
            {lowRms, Cause::RejectedByRms, "rejected by RMS"},
            {boundaryOffset, Cause::RejectedByBoundaryOffset, "rejected by boundary offset"},
            {outOfRange, Cause::RejectedOutOfRange, "rejected outside cycle length range"},
            {spectralError, Cause::RejectedBySpectralError, "spectral analysis error"},
            {tooFewAccepted, Cause::InsufficientAcceptedCycles, "only 5 accepted cycle(s)"}};
        for (const auto &[diagnostic, cause, fragment] : classified)
        {
            INFO(fragment);
            REQUIRE(detection::classifyNotEnoughCyclesCause(diagnostic) == cause);
            REQUIRE(detection::formatNotEnoughCyclesDiagnostic(diagnostic, config, kCorpusSampleRate).find(fragment) !=
                    std::string::npos);
        }

        const auto tempRoot = wfcttl::tests::uniqueTempRoot("analyze_failure_causes");
        const auto analyzeDetail = [&tempRoot](const corpus::CorpusSignal &signal,
                                               const ui::RuntimeSettingsSnapshot &settings) {
            const auto wavPath = tempRoot / (signal.name + ".wav");
            REQUIRE(writeAudioBufferWavFile(wavPath, signal.buffer));
            const auto result = runAnalyzeSync(wavPath, settings);
            REQUIRE_FALSE(result.success);
            REQUIRE(result.error == core::ErrorCode::NotEnoughCyclesAfterDetection);
            return result.errorDetail;
        };
        const ui::RuntimeSettingsSnapshot defaults;

        REQUIRE(analyzeDetail(corpus::makeWhiteNoiseSignal("noise_no_voiced", kCorpusOneSecondSamples), defaults)
                    .find("no voiced frames") != std::string::npos);

        auto narrowRange = defaults;
        narrowRange.detection.minCycleLength = kRangeMinCycleLength;
        narrowRange.detection.maxCycleLength = kRangeMaxCycleLength;
        const auto shortPeriod = analyzeDetail(corpus::makePeriodicSignal("short_period", corpus::WaveformKind::Sine,
                                                                          kShortPeriodSamples, kCorpusOneSecondSamples),
                                               narrowRange);
        REQUIRE(shortPeriod.find("Too few single periods within [200, 600]") != std::string::npos);
        REQUIRE(shortPeriod.find("Widen the cycle length range") != std::string::npos);

        corpus::VariantOptions quiet{};
        quiet.amplitude = kLowRmsAmplitude;
        quiet.endAmplitude = kLowRmsAmplitude;
        auto highRmsFloor = defaults;
        highRmsFloor.detection.minCycleRms = kHighMinCycleRms;
        REQUIRE(analyzeDetail(corpus::makePeriodicSignal("low_rms", corpus::WaveformKind::Sine, kLowRmsPeriodSamples,
                                                         kCorpusOneSecondSamples, quiet),
                              highRmsFloor)
                    .find("rejected by RMS") != std::string::npos);

        corpus::VariantOptions offset{};
        offset.amplitude = kBoundaryOffsetAmplitude;
        offset.endAmplitude = kBoundaryOffsetAmplitude;
        offset.dcOffset = kBoundaryOffsetDc;
        auto tightOffset = defaults;
        tightOffset.detection.maxBoundaryOffset = kTightMaxBoundaryOffset;
        REQUIRE(analyzeDetail(corpus::makePeriodicSignal("boundary_offset", corpus::WaveformKind::Sine,
                                                         kBoundaryOffsetPeriodSamples, kCorpusOneSecondSamples, offset),
                              tightOffset)
                    .find("rejected by boundary offset") != std::string::npos);

        REQUIRE(analyzeDetail(corpus::makePeriodicSignal("too_few_cycles", corpus::WaveformKind::Sine,
                                                         kInsufficientAcceptedPeriodSamples, kInsufficientAcceptedSamples),
                              defaults)
                    .find("accepted cycle(s) from") != std::string::npos);
    }
}
