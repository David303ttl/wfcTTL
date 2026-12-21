// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "app/preview_request.h"
#include "core/constants.h"
#include "dsp/loop_conditioning.h"
#include "dsp/loop_preparation.h"
#include "dsp_test_utils.h"
#include "export/packager_internal.h"

namespace constants = david303ttl::wfcTTL::core::constants;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace test_utils = wfcttl::tests;
namespace app = david303ttl::wfcTTL::app;
using test_utils::areBitIdentical;
using test_utils::computeMean;
using test_utils::generateSine;
using test_utils::makeDefaultConfig;
using test_utils::makeSineWithPositiveZeroCrossing;

namespace {

constexpr size_t kNoDcPeriodSamples = 480U;
constexpr float kNearEpsilonSampleA = 1.0e-11f;
constexpr float kNearEpsilonSampleB = 3.0e-11f;
constexpr float kNearEpsilonSampleC = -1.0e-11f;
constexpr float kNearEpsilonSampleD = 1.0e-11f;

}

TEST_CASE("Loop preparation", "[preview][export][parity][loop_preparation][determinism][failure][report][config]")
{
    SECTION("Preview prepares the same normalized frame as export and preserves pitch at the device rate")
    {
        auto source = std::make_shared<const std::vector<float>>(makeSineWithPositiveZeroCrossing(1024));
        constexpr size_t start = 123;
        constexpr size_t count = 600;
        constexpr int frameLength = 512;
        const int exportRate = GENERATE(david303ttl::wfcTTL::core::constants::kExportSampleRate44k1,
                                        david303ttl::wfcTTL::core::constants::kDefaultSampleRate);
        const int deviceRate = 2 * exportRate;
        app::PreviewRequest request{source, start, count, exportRate};
        request.preparation.sampleRate = exportRate;
        request.preparation.frameLength = frameLength;
        exporting::CycleInput cycle;
        cycle.samples = dsp::extractLoop(*source, static_cast<int>(start), static_cast<int>(start + count));
        for (const auto policy : {exporting::ResamplerPolicy::HighQualityBandlimited,
                                  exporting::ResamplerPolicy::LinearFallback})
        {
            request.preparation.resamplerPolicy = policy;
            const auto expected = exporting::prepareFrame(cycle, request.preparation);
            REQUIRE(expected);
            const auto preview = app::preparePreviewAudio(request, exportRate);
            REQUIRE(preview);
            CHECK(preview.value() == expected.value().samples);
            const auto peak = std::max_element(preview.value().begin(), preview.value().end(),
                                               [](float a, float b) { return std::abs(a) < std::abs(b); });
            REQUIRE(peak != preview.value().end());
            CHECK(std::abs(*peak) == Approx(std::pow(10.0f, -0.1f / 20.0f)).margin(0.0001f));
            const auto converted = app::preparePreviewAudio(request, deviceRate);
            REQUIRE(converted);
            CHECK(converted.value().size() == 2U * preview.value().size());
            for (size_t index = 0; index < preview.value().size(); ++index)
                CHECK(converted.value()[index * 2U] == Approx(preview.value()[index]).margin(0.02f));
        }
    }

    SECTION("Preparation is deterministic, rejects invalid input and config, and reports its decisions")
    {
        using david303ttl::wfcTTL::core::ErrorCode;
        const auto input = makeSineWithPositiveZeroCrossing(1024);
        auto config = makeDefaultConfig();

        dsp::LoopPreparationReport report;
        const auto first = dsp::prepareLoopForPlaybackOrExport(input, config, &report);
        REQUIRE(first);
        REQUIRE(report.phaseAlignmentOffset > 0);
        REQUIRE(report.inputLength == input.size());
        REQUIRE(report.outputLength == static_cast<size_t>(config.targetFrameLength));
        REQUIRE(report.outputLength == first.value().size());
        REQUIRE_FALSE(report.usedFallbackResampler);
        const auto second = dsp::prepareLoopForPlaybackOrExport(input, config, nullptr);
        REQUIRE(second);
        REQUIRE(areBitIdentical(first.value(), second.value()));

        for (const int sourceRate : {44100, 48000})
        {
            for (const int targetRate : {44100, 48000})
            {
                for (const int frameLength : {256, 512, 1024, 2048})
                {
                    auto sized = makeDefaultConfig();
                    sized.sourceSampleRate = sourceRate;
                    sized.targetSampleRate = targetRate;
                    sized.targetFrameLength = frameLength;
                    const auto result = dsp::prepareLoopForPlaybackOrExport(input, sized, nullptr);
                    REQUIRE(result);
                    REQUIRE(result.value().size() == static_cast<size_t>(frameLength));
                }
            }
        }

        auto minimum = makeDefaultConfig();
        minimum.targetFrameLength = 2;
        const auto minimumResult = dsp::prepareLoopForPlaybackOrExport(std::vector<float>{-0.5f, 0.5f}, minimum, nullptr);
        REQUIRE(minimumResult);
        REQUIRE(minimumResult.value().size() == 2);

        dsp::LoopPreparationReport emptyReport;
        const auto empty = dsp::prepareLoopForPlaybackOrExport({}, config, &emptyReport);
        REQUIRE_FALSE(empty);
        REQUIRE(empty.error().code == ErrorCode::InvalidAudio);
        REQUIRE(emptyReport.inputLength == 0);
        const auto tooShort = dsp::prepareLoopForPlaybackOrExport(std::vector<float>{0.5f}, config, nullptr);
        REQUIRE_FALSE(tooShort);
        REQUIRE(tooShort.error().code == ErrorCode::AudioTooShort);
        const auto noCrossing = dsp::prepareLoopForPlaybackOrExport(std::vector<float>(100, 0.5f), config, nullptr);
        REQUIRE_FALSE(noCrossing);
        REQUIRE(noCrossing.error().code == ErrorCode::InvalidAudio);

        const auto shortInput = makeSineWithPositiveZeroCrossing(100);
        const auto requireInvalid = [&shortInput](const auto &configure) {
            auto candidate = makeDefaultConfig();
            configure(candidate);
            const auto result = dsp::prepareLoopForPlaybackOrExport(shortInput, candidate, nullptr);
            REQUIRE_FALSE(result);
            REQUIRE(result.error().code == ErrorCode::InvalidAudio);
            REQUIRE_FALSE(dsp::validateLoopPreparationConfig(candidate));
        };
        requireInvalid([](dsp::LoopPreparationConfig &c) { c.sourceSampleRate = 0; });
        requireInvalid([](dsp::LoopPreparationConfig &c) { c.sourceSampleRate = -44100; });
        requireInvalid([](dsp::LoopPreparationConfig &c) { c.targetSampleRate = 0; });
        requireInvalid([](dsp::LoopPreparationConfig &c) { c.targetFrameLength = 0; });
        requireInvalid([](dsp::LoopPreparationConfig &c) { c.targetFrameLength = -256; });

        config.resamplerPolicy = exporting::ResamplerPolicy::LinearFallback;
        dsp::LoopPreparationReport fallbackReport;
        REQUIRE(dsp::prepareLoopForPlaybackOrExport(input, config, &fallbackReport));
        REQUIRE(fallbackReport.usedFallbackResampler);

        config.phaseAlign = false;
        config.removeDc = false;
        REQUIRE(dsp::validateLoopPreparationConfig(config));
        const auto aligned = generateSine(100.0f, 48000.0f, 1024, 0.0f);
        dsp::LoopPreparationReport alignedReport;
        const auto alignedResult = dsp::prepareLoopForPlaybackOrExport(aligned, config, &alignedReport);
        REQUIRE(alignedResult);
        REQUIRE(alignedReport.phaseAlignmentOffset == 0);
        REQUIRE_FALSE(alignedReport.dcRemoved);
        REQUIRE(alignedReport.outputLength == static_cast<size_t>(config.targetFrameLength));
        const auto withDc = generateSine(100.0f, 48000.0f, 1024, -wfcttl::tests::kHalfPi, 0.3f);
        dsp::LoopPreparationReport dcKeptReport;
        REQUIRE(dsp::prepareLoopForPlaybackOrExport(withDc, config, &dcKeptReport));
        REQUIRE_FALSE(dcKeptReport.dcRemoved);

        config.removeDc = true;
        config.sourceSampleRate = 44100;
        config.targetSampleRate = 48000;
        for (const auto policy : {exporting::ResamplerPolicy::HighQualityBandlimited,
                                  exporting::ResamplerPolicy::LinearFallback})
        {
            config.resamplerPolicy = policy;
            const auto runA = dsp::prepareLoopForPlaybackOrExport(input, config, nullptr);
            const auto runB = dsp::prepareLoopForPlaybackOrExport(input, config, nullptr);
            REQUIRE(runA);
            REQUIRE(runB);
            REQUIRE(areBitIdentical(runA.value(), runB.value()));
        }

        auto dcConfig = makeDefaultConfig();
        dcConfig.removeDc = true;
        dcConfig.phaseAlign = false;
        const auto offset = generateSine(100.0f, 48000.0f, 1024, -wfcttl::tests::kHalfPi, 0.5f);
        dsp::LoopPreparationReport removedReport;
        const auto removed = dsp::prepareLoopForPlaybackOrExport(offset, dcConfig, &removedReport);
        REQUIRE(removed);
        REQUIRE(removedReport.dcRemoved);
        REQUIRE(std::abs(computeMean(removed.value())) < 1.0e-2);
        const auto clean = generateSine(100.0f, 48000.0f, kNoDcPeriodSamples * 2, 0.0f, 0.0f);
        dsp::LoopPreparationReport cleanReport;
        REQUIRE(dsp::prepareLoopForPlaybackOrExport(clean, dcConfig, &cleanReport));
        REQUIRE_FALSE(cleanReport.dcRemoved);
        const std::vector<float> nearEpsilon{kNearEpsilonSampleA, kNearEpsilonSampleB, kNearEpsilonSampleC,
                                             kNearEpsilonSampleD};
        dsp::LoopPreparationReport epsilonReport;
        REQUIRE(dsp::prepareLoopForPlaybackOrExport(nearEpsilon, dcConfig, &epsilonReport));
        REQUIRE_FALSE(epsilonReport.dcRemoved);
    }
}
