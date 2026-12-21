// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "memory_test_utils.h"
#include "test_utils.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "core/error.h"
#include "detection/detector.h"
#include "io/audio_file_loader.h"
#include "pipeline/orchestrator.h"
#include "real_audio_fixtures.h"
#include "real_audio_test_defaults.h"
#include "ui/frame_view.h"

namespace core = david303ttl::wfcTTL::core;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace detection = david303ttl::wfcTTL::detection;
namespace io = david303ttl::wfcTTL::io;
namespace fixtures = david303ttl::wfcTTL::tests::fixtures;
namespace defaults = david303ttl::wfcTTL::tests::defaults;
namespace ui = david303ttl::wfcTTL::ui;

namespace {

constexpr int kMaxMsWin10Le30S = 5000;
constexpr int kMaxMsWin10Le120S = 16000;
constexpr int kMaxMsWin10Le600S = 70000;
constexpr int kMaxMbWin10Le30S = 500;
constexpr int kMaxMbWin10Le120S = 1100;
constexpr int kMaxMbWin10Le600S = 2600;

constexpr double kPerfExcerptSeconds = 18.0;
constexpr double kMaxPipelineMs = 10000.0;
constexpr double kMaxAnalyzeMs = 6500.0;
constexpr double kMaxSelectMs = 2500.0;
constexpr double kMaxExportMs = 3500.0;
constexpr double kMaxMemoryDeltaMb = 450.0;

constexpr int kWaveformViewWidthPx = 1500;
constexpr int kWaveformViewHeightPx = 180;
constexpr float kWaveformZoomStep = 1.3f;
constexpr float kWaveformDetailZoom = 1.0f;
constexpr double kMaxFirstOverviewPaintMs = 150.0;
constexpr double kMaxZoomStepMs = 20.0;

using wfcttl::tests::readPeakWorkingSetMb;
using wfcttl::tests::readWorkingSetMb;
using wfcttl::tests::uniqueTempRoot;

double stageMs(const pipeline::PipelineReport &report, const std::string &stageName)
{
    const auto it =
        std::find_if(report.stageTimings.begin(), report.stageTimings.end(), [&stageName](const auto &timing) {
            return timing.stageName == stageName;
        });
    REQUIRE(it != report.stageTimings.end());
    return it->elapsedMs;
}

[[nodiscard]] double elapsedMsSince(const std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

}

TEST_CASE("Real-audio runtime and memory budgets", "[performance][detector][memory][wav][regression]")
{
    SECTION("SCWS WAV detection meets runtime and memory budgets")
    {
        const auto verifyWindow = [](const char *label, const io::DecodeWindow &window, const int budgetMs,
                                     const int budgetMb, const size_t minCycles) {
            const auto decoded = fixtures::loadScwsWav(window);
            REQUIRE(decoded);

            detection::Detector detector;
            const auto started = std::chrono::steady_clock::now();
            const auto result = detector.run(decoded.value(), detection::Mode::Analysis,
                                             defaults::makeAppDefaultDetectionConfig());
            const double elapsedMs = elapsedMsSince(started);
            const double peakMb = readPeakWorkingSetMb();

            REQUIRE(result);
            REQUIRE(result.value().cycles.size() >= minCycles);
            UNSCOPED_INFO("SCWS " << label << " (" << decoded.value().numFrames() << " frames @ "
                                  << decoded.value().sampleRate() << " Hz): elapsed=" << elapsedMs << " ms (budget "
                                  << budgetMs << "), peak=" << peakMb << " MB (budget " << budgetMb
                                  << "), cycles=" << result.value().cycles.size());
            CHECK(elapsedMs <= static_cast<double>(budgetMs));
            CHECK(peakMb <= static_cast<double>(budgetMb));
        };

        verifyWindow("30 s", fixtures::first30Seconds(), kMaxMsWin10Le30S,
                     kMaxMbWin10Le30S, defaults::kScwsFirst30sMinCycles);
        verifyWindow("120 s", io::DecodeWindow{0, defaults::kScws120sExcerptDurationSeconds},
                     kMaxMsWin10Le120S, kMaxMbWin10Le120S,
                     defaults::kScwsFullFileMinCycles);
        verifyWindow("full file", io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate), kMaxMsWin10Le600S,
                     kMaxMbWin10Le600S, defaults::kScwsFullFileMinCycles);
    }

    SECTION("Performance regression guard keeps real-audio pipeline within budgets")
    {
        const auto decoded = fixtures::loadScwsWav(io::DecodeWindow{0, kPerfExcerptSeconds});
        REQUIRE(decoded);

        pipeline::PipelineOrchestrator orchestrator;
        const auto root = uniqueTempRoot("perf_guard");
        const auto startMemory = readWorkingSetMb();
        const auto start = std::chrono::steady_clock::now();
        const auto result = orchestrator.run(
            {decoded.value(), defaults::makePipelineConfig(root, "sess_perf_guard", "exp_perf_guard",
                                                           fixtures::scwsWavPath().filename())});
        const auto elapsedMs = elapsedMsSince(start);
        const auto endMemory = readWorkingSetMb();

        REQUIRE(result);
        REQUIRE(result.value().terminalState == pipeline::TerminalState::Completed);
        REQUIRE(result.value().determinismVerified);
        REQUIRE(elapsedMs <= kMaxPipelineMs);
        REQUIRE(stageMs(result.value(), "analyze") <= kMaxAnalyzeMs);
        REQUIRE(stageMs(result.value(), "select") <= kMaxSelectMs);
        REQUIRE(stageMs(result.value(), "export") <= kMaxExportMs);
        REQUIRE((endMemory - startMemory) <= kMaxMemoryDeltaMb);
    }

    SECTION("Waveform overview of a full-length file stays within budget")
    {
        const auto decoded = fixtures::loadScwsWav(io::DecodePolicy::importFullFile(
            david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
        REQUIRE(decoded);
        const auto channel = decoded.value().channel(0);

        ui::FrameViewComponent view;
        view.setSize(kWaveformViewWidthPx, kWaveformViewHeightPx);
        view.setSamples(std::vector<float>(channel.begin(), channel.end()));
        view.fitSampleRange(0, view.sampleCount());
        juce::Image image(juce::Image::RGB, kWaveformViewWidthPx, kWaveformViewHeightPx, true);
        juce::Graphics graphics(image);

        auto start = std::chrono::steady_clock::now();
        view.paint(graphics);
        const double firstPaintMs = elapsedMsSince(start);

        int steps = 0;
        start = std::chrono::steady_clock::now();
        for (auto zoom = view.zoomLevel() * kWaveformZoomStep; zoom < kWaveformDetailZoom;
             zoom *= kWaveformZoomStep)
        {
            view.setZoomLevel(zoom);
            view.paint(graphics);
            ++steps;
        }
        REQUIRE(steps > 0);
        const double stepMs = elapsedMsSince(start) / static_cast<double>(steps);

        UNSCOPED_INFO("overview of " << view.sampleCount() << " samples: first paint "
                                     << firstPaintMs << " ms (budget " << kMaxFirstOverviewPaintMs
                                     << "), zoom step " << stepMs << " ms (budget "
                                     << kMaxZoomStepMs << ")");
        CHECK(firstPaintMs <= kMaxFirstOverviewPaintMs);
        CHECK(stepMs <= kMaxZoomStepMs);
    }
}
