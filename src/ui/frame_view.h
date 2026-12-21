// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_FRAME_VIEW_H
#define DAVID303TTL_WFCTTL_UI_FRAME_VIEW_H

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/min_max_pyramid.h"

namespace david303ttl::wfcTTL::ui {

inline constexpr int kBoundarySnapSearchRadiusSamples = 128;

struct FrameViewViewport
{
    float zoomLevel{1.0f};
    int scrollOffset{0};
};

struct RegionSelection
{
    int startSample{0};
    int endSample{0};
    bool enabled{false};
};

class FrameViewComponent : public juce::Component, private juce::Timer
{
  public:
    FrameViewComponent();
    ~FrameViewComponent() override = default;

    void setSamples(const std::vector<float> &samples);
    void setSamples(std::vector<float> &&samples);
    void setSamples(std::shared_ptr<const std::vector<float>> samples);
    void setOverviewSummary(std::shared_ptr<const MinMaxPyramid> overview);
    [[nodiscard]] std::shared_ptr<const std::vector<float>> sampleSnapshot() const noexcept;
    void setBoundaries(const std::vector<int> &boundaries);
    void setSampleRate(float sampleRate) noexcept;
    void clear();
    void setRegionSelection(const RegionSelection &selection);
    void clearRegionSelection();
    void setRegionLengthLockSamples(std::optional<int> lockedLengthSamples) noexcept;
    void setRegionSelectionChangeCallback(std::function<void(const RegionSelection &)> callback);
    void setBoundaryEditingEnabled(bool enabled) noexcept;
    void setBoundaryEditMinSpacingSamples(int minSpacingSamples) noexcept;
    void setBoundarySnapToZeroCrossingEnabled(bool enabled) noexcept;
    void setBoundaryChangeCallback(std::function<void(const std::vector<int> &)> callback);
    void setBoundaryDragEndedCallback(std::function<void()> callback);
    [[nodiscard]] bool moveBoundaryToSample(size_t boundaryIndex, int sampleIndex);
    [[nodiscard]] static int snapBoundarySampleToZeroCrossing(std::span<const float> samples,
                                                              int requestedSample) noexcept;

    void setZoomLevel(float zoom);
    void zoomStep(bool zoomIn);
    void setScrollOffset(int offset);
    void centerOnSample(int sampleIndex);
    void fitSampleRange(int startSample, int endSample);
    void resetViewport();

    [[nodiscard]] float zoomLevel() const noexcept;
    [[nodiscard]] int scrollOffset() const noexcept;
    [[nodiscard]] int totalWidth() const noexcept;
    [[nodiscard]] int sampleCount() const noexcept;
    [[nodiscard]] float sampleRate() const noexcept;
    [[nodiscard]] int hitTestBoundary(int pixelX) const;
    [[nodiscard]] const std::vector<int> &boundaries() const noexcept;
    void restoreViewport(const FrameViewViewport &viewport);

    void paint(juce::Graphics &g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;
    void mouseWheelMove(const juce::MouseEvent &event, const juce::MouseWheelDetails &wheel) override;

  private:
    void timerCallback() override;
    void updateVirtualWidth();
    void clampScrollOffset();
    [[nodiscard]] int sampleToPixel(int sampleIndex) const noexcept;
    [[nodiscard]] int pixelToSample(int pixelX) const noexcept;
    [[nodiscard]] float sampleValueToY(float value, int height) const noexcept;
    void drawWaveform(juce::Graphics &g, int width, int height);
    void drawSampleTrace(juce::Graphics &g, int width, int height) const;
    void drawRegionSelection(juce::Graphics &g, int width, int height);
    void drawBoundaries(juce::Graphics &g, int width, int height);
    void drawBoundaryLabels(juce::Graphics &g, int width);
    [[nodiscard]] int snapBoundarySampleToZeroCrossing(int requestedSample) const noexcept;
    [[nodiscard]] RegionSelection clampRegionSelection(const RegionSelection &selection) const noexcept;
    [[nodiscard]] RegionSelection applyLockedRegionLength(const RegionSelection &selection,
                                                          bool anchorStart) const noexcept;
    [[nodiscard]] int clampBoundarySample(int boundaryIndex, int requestedSample) const noexcept;
    void publishBoundaryChange();
    [[nodiscard]] int hitTestRegionHandle(int pixelX) const noexcept;
    void publishRegionSelection();
    void scheduleRepaint();
    [[nodiscard]] const std::vector<float> &samples() const noexcept;

    std::vector<int> boundaries_;
    std::shared_ptr<const MinMaxPyramid> overviewSummary_;
    float sampleRate_{0.0f};
    float zoomLevel_{1.0f};
    int scrollOffset_{0};
    int dragStartScrollOffset_{0};
    int virtualWidthPixels_{0};
    std::optional<RegionSelection> regionSelection_;
    std::optional<int> lockedRegionLengthSamples_;
    std::function<void(const RegionSelection &)> regionSelectionChangeCallback_;
    std::function<void(const std::vector<int> &)> boundaryChangeCallback_;
    std::function<void()> boundaryDragEndedCallback_;
    bool draggingRegionStart_{false};
    bool draggingRegionEnd_{false};
    bool boundaryEditingEnabled_{false};
    int boundaryEditMinSpacingSamples_{1};
    bool boundarySnapToZeroCrossingEnabled_{false};
    int draggedBoundaryIndex_{-1};
    std::chrono::steady_clock::time_point lastRepaintAt_;
};

}

#endif
