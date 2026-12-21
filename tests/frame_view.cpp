// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include "ui/frame_view.h"
#include "ui/helpers/frame_view_helpers.h"

namespace ui = david303ttl::wfcTTL::ui;

namespace {

constexpr int kComponentWidth = 500;
constexpr int kComponentHeight = 180;
constexpr float kSampleFillValue = 0.1f;
constexpr float kWaveformFlat = 0.0f;
constexpr int kBoundaryA = 100;
constexpr int kBoundaryB = 240;
constexpr int kBoundaryC = 360;
constexpr int kLongFileComponentWidth = 10;
constexpr int kLongFileSampleCount = 200'000;
constexpr int kWideFileSampleCount = 2'000'000;
constexpr float kWideFileZoom = 0.75f;
constexpr int kSpikeSample = 1'000'001;
constexpr int kSpikePixel = 750'001;
constexpr int kSpikeColumn = 250;
constexpr int kNearTopRow = 20;

[[nodiscard]] juce::Image renderFrame(ui::FrameViewComponent &view)
{
    juce::Image image(juce::Image::RGB, view.getWidth(), view.getHeight(), true);
    juce::Graphics graphics(image);
    view.paint(graphics);
    return image;
}

[[nodiscard]] bool hasWaveformAt(const juce::Image &image, const int x, const int y)
{
    const auto pixel = image.getPixelAt(x, y);
    return pixel.getGreen() > pixel.getRed() && pixel.getGreen() > 64;
}

}

TEST_CASE("Frame view", "[ui][frame_view]")
{
    ui::FrameViewComponent frameView;
    frameView.setSize(kComponentWidth, kComponentHeight);
    frameView.setSamples(std::vector<float>(256, kSampleFillValue));
    frameView.setZoomLevel(0.00000001f);
    REQUIRE(frameView.zoomLevel() == Approx(0.0000001f));
    frameView.setZoomLevel(150.0f);
    REQUIRE(frameView.zoomLevel() == Approx(100.0f));
    frameView.setScrollOffset(-50);
    REQUIRE(frameView.scrollOffset() == 0);

    auto samples = std::make_shared<const std::vector<float>>(std::vector<float>{-0.5f, 0.0f, 0.5f});
    const std::weak_ptr<const std::vector<float>> lifetime = samples;
    frameView.setSamples(samples);
    REQUIRE(frameView.sampleCount() == 3);
    REQUIRE(frameView.sampleSnapshot() == samples);
    samples.reset();
    CHECK_FALSE(lifetime.expired());
    frameView.clear();
    CHECK(frameView.sampleCount() == 0);
    CHECK(frameView.sampleSnapshot() == nullptr);
    CHECK(lifetime.expired());

    ui::FrameViewComponent longView;
    longView.setSize(kLongFileComponentWidth, kComponentHeight);
    longView.setSamples(std::vector<float>(kLongFileSampleCount, kSampleFillValue));
    longView.fitSampleRange(0, longView.sampleCount());
    REQUIRE(longView.zoomLevel() < 0.0001f);
    CHECK(longView.totalWidth() <= longView.getWidth() + 1);
    CHECK(longView.scrollOffset() == 0);
    longView.setSamples(std::vector<float>(kLongFileSampleCount * 2, kSampleFillValue));
    longView.fitSampleRange(0, longView.sampleCount());
    CHECK(longView.totalWidth() <= longView.getWidth() + 1);
    CHECK(longView.totalWidth() >= longView.getWidth() - 1);

    frameView.setSamples(std::vector<float>(512, kWaveformFlat));
    frameView.setBoundaries({kBoundaryA, kBoundaryB, kBoundaryC});
    REQUIRE(frameView.hitTestBoundary(102) == 0);
    REQUIRE(frameView.hitTestBoundary(280) == -1);

    frameView.setSamples(std::vector<float>(1024, kWaveformFlat));
    frameView.setBoundaries({0, 256, 512, 768, 1024});
    frameView.setBoundaryEditMinSpacingSamples(64);
    REQUIRE(frameView.moveBoundaryToSample(2, 290));
    REQUIRE(frameView.boundaries()[2] == 320);
    REQUIRE(frameView.moveBoundaryToSample(0, 10));
    REQUIRE(frameView.boundaries().front() == 10);
    REQUIRE(frameView.moveBoundaryToSample(4, 900));
    REQUIRE(frameView.boundaries().back() == 900);

    std::vector<float> stepSamples(1024, 0.5f);
    for (size_t i = 300; i < stepSamples.size(); ++i)
    {
        stepSamples[i] = -0.5f;
    }
    frameView.setSamples(stepSamples);
    frameView.setBoundaries({0, 200, 400, 1024});
    frameView.setBoundarySnapToZeroCrossingEnabled(false);
    REQUIRE(frameView.moveBoundaryToSample(2, 298));
    REQUIRE(frameView.boundaries()[2] == 298);
    frameView.setBoundaries({0, 200, 400, 1024});
    frameView.setBoundarySnapToZeroCrossingEnabled(true);
    REQUIRE(frameView.moveBoundaryToSample(2, 298));
    REQUIRE(frameView.boundaries()[2] == 300);

    std::vector<float> lookup(600, 0.5f);
    for (size_t i = 300; i < lookup.size(); ++i)
    {
        lookup[i] = -0.5f;
    }
    REQUIRE(ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(lookup, 428) == 300);
    REQUIRE(ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(lookup, 429) == 429);
    REQUIRE(ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(lookup, 900) == 600);
    std::fill(lookup.begin(), lookup.end(), 0.5f);
    for (size_t i = 298; i < 302; ++i)
    {
        lookup[i] = -0.5f;
    }
    REQUIRE(ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(lookup, 300) == 298);

    ui::FrameViewComponent renderView;
    renderView.setSize(64, 100);
    renderView.setSamples({-1.0f, 1.0f, -1.0f});
    renderView.setZoomLevel(20.0f);
    const auto full = renderFrame(renderView);
    CHECK(hasWaveformAt(full, 5, 75));
    CHECK_FALSE(hasWaveformAt(full, 5, 94));
    CHECK_FALSE(hasWaveformAt(full, 55, 94));
    renderView.setSize(24, 100);
    renderView.setScrollOffset(5);
    const auto panned = renderFrame(renderView);
    CHECK(hasWaveformAt(panned, 5, 56));

    renderView.setSize(64, 100);
    renderView.setSamples({0.0f, -1.0f, 1.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f});
    renderView.setZoomLevel(0.25f);
    const auto overview = renderFrame(renderView);
    CHECK(hasWaveformAt(overview, 1, 20));
    CHECK(hasWaveformAt(overview, 1, 90));
    CHECK_FALSE(hasWaveformAt(overview, 16, 20));

    ui::FrameViewComponent wideView;
    wideView.setSize(kComponentWidth, kComponentHeight);
    std::vector<float> spiked(kWideFileSampleCount, kWaveformFlat);
    spiked[kSpikeSample] = 1.0f;
    wideView.setSamples(spiked);
    wideView.setZoomLevel(kWideFileZoom);
    wideView.setScrollOffset(kSpikePixel - kSpikeColumn);
    const auto wide = renderFrame(wideView);
    CHECK(hasWaveformAt(wide, kSpikeColumn, kNearTopRow));
    CHECK_FALSE(hasWaveformAt(wide, kSpikeColumn / 2, kNearTopRow));
    CHECK_FALSE(hasWaveformAt(wide, kComponentWidth - 1, kNearTopRow));

    std::vector<float> sourceCycle(3000, kWaveformFlat);
    std::vector<float> displayCycle;
    std::vector<int> cycleBoundaries;
    ui::helpers::detail::buildTiledCycle(sourceCycle, displayCycle, cycleBoundaries);
    REQUIRE(displayCycle.size() == sourceCycle.size());
    REQUIRE(cycleBoundaries.size() >= 2U);
    REQUIRE(cycleBoundaries.front() == 0);
    REQUIRE(cycleBoundaries.back() == static_cast<int>(displayCycle.size()));
}
