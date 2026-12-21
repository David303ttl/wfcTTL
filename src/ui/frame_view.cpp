// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/frame_view.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr float kZoomMin = 0.0000001f;
constexpr float kZoomDefault = 1.0f;
constexpr float kSampleDetailZoom = 1.0f;
constexpr float kZoomMax = 100.0f;
constexpr float kZoomStep = 1.3f;
constexpr float kHalfScale = 0.5f;
constexpr float kSampleValueMin = -1.0f;
constexpr float kSampleValueMax = 1.0f;
constexpr int kFirstIndex = 0;
constexpr int kIndexStep = 1;
constexpr int kNoBoundaryHit = -1;
constexpr int kMaxOffsetMargin = 1;
constexpr int kMinWaveformSpanPixels = 1;
constexpr int kMinHitThresholdSamples = 1;
constexpr int kScrollOffsetMin = 0;
constexpr int kVirtualWidthMin = 1;
constexpr int kVirtualWidthMargin = kMaxOffsetMargin;
constexpr int kScrollStepPixels = 96;
constexpr int kMouseDragThresholdPixels = 4;
constexpr int kBoundaryLabelInset = 2;
constexpr int kBoundaryMarkerWidth = 2;
constexpr int kBoundaryLineThicknessPixels = 2;
constexpr int kBoundaryHandleHalfWidthPixels = 6;
constexpr int kBoundaryHandleHeightPixels = 10;
constexpr int kBoundaryLabelWidth = 36;
constexpr int kBoundaryLabelHeight = 12;
constexpr int kBoundaryLabelMinSpacing = 40;
constexpr int kWaveformInsetTop = 18;
constexpr int kWaveformInsetBottom = 6;
constexpr int kBoundaryHitThresholdPixels = 16;
constexpr int kEmptyLabelFontHeight = 11;
constexpr int kBoundaryLabelFontHeight = 10;
constexpr int kRegionHandleHalfWidthPixels = 5;
constexpr int kRegionEdgeThicknessPixels = 2;
constexpr int kRegionHandleHeightPixels = 10;
constexpr int kRegionHandleNone = -1;
constexpr int kRegionHandleStart = 0;
constexpr int kRegionHandleEnd = 1;
constexpr int kRepaintIntervalMs = 33;
constexpr int kDefaultTimerDelayMs = 1;
constexpr char kNoWaveformText[] = "No waveform loaded";

const juce::Colour kBackgroundColour = juce::Colour::fromFloatRGBA(0.08f, 0.08f, 0.10f, 1.0f);
const juce::Colour kWaveformColour = juce::Colour::fromFloatRGBA(0.30f, 0.85f, 0.75f, 0.95f);
const juce::Colour kBoundaryColour = juce::Colour::fromFloatRGBA(1.0f, 0.55f, 0.10f, 0.85f);
const juce::Colour kRegionEdgeColour = juce::Colour::fromFloatRGBA(1.0f, 0.92f, 0.20f, 0.98f);
const juce::Colour kLabelColour = juce::Colour::fromFloatRGBA(0.82f, 0.82f, 0.84f, 0.88f);
const juce::Colour kCenterLineColour = juce::Colour::fromFloatRGBA(0.25f, 0.25f, 0.28f, 0.85f);

[[nodiscard]] int clampVirtualWidth(const size_t sampleCount, const float zoomLevel) noexcept
{
    if (sampleCount == 0)
    {
        return kScrollOffsetMin;
    }

    const double width = static_cast<double>(sampleCount) * static_cast<double>(zoomLevel);
    if (width >= static_cast<double>(std::numeric_limits<int>::max()))
    {
        return std::numeric_limits<int>::max();
    }
    return std::max(kVirtualWidthMin, static_cast<int>(std::ceil(width)));
}

[[nodiscard]] int clampPositive(const int value) noexcept
{
    return std::max(kScrollOffsetMin, value);
}

[[nodiscard]] bool sampleHasZeroCrossingAtBoundary(const std::span<const float> samples,
                                                   const int boundarySample) noexcept
{
    if (boundarySample <= kScrollOffsetMin || boundarySample >= static_cast<int>(samples.size()))
    {
        return false;
    }

    const auto left = samples[static_cast<size_t>(boundarySample - kIndexStep)];
    const auto right = samples[static_cast<size_t>(boundarySample)];
    return (left <= core::constants::kZeroFloat && right >= core::constants::kZeroFloat) ||
           (left >= core::constants::kZeroFloat && right <= core::constants::kZeroFloat);
}

[[nodiscard]] int nearestZeroCrossing(const std::span<const float> samples, const int requestedSample) noexcept
{
    const auto sampleCount = static_cast<int>(samples.size());
    if (sampleCount <= kIndexStep)
    {
        return std::clamp(requestedSample, kScrollOffsetMin, sampleCount);
    }

    const auto clamped = std::clamp(requestedSample, kScrollOffsetMin, sampleCount);
    if (clamped <= kScrollOffsetMin || clamped >= sampleCount)
    {
        return clamped;
    }

    const auto searchStart = std::max(kIndexStep, clamped - kBoundarySnapSearchRadiusSamples);
    const auto searchEnd = std::min(sampleCount - kIndexStep, clamped + kBoundarySnapSearchRadiusSamples);
    auto bestBoundary = clamped;
    auto bestDistance = std::numeric_limits<int>::max();
    for (int candidate = searchStart; candidate <= searchEnd; ++candidate)
    {
        if (!sampleHasZeroCrossingAtBoundary(samples, candidate))
        {
            continue;
        }

        const auto distance = std::abs(candidate - clamped);
        if (distance < bestDistance || (distance == bestDistance && candidate < bestBoundary))
        {
            bestDistance = distance;
            bestBoundary = candidate;
        }
    }

    return bestDistance == std::numeric_limits<int>::max() ? clamped : bestBoundary;
}
}

FrameViewComponent::FrameViewComponent() : lastRepaintAt_(std::chrono::steady_clock::now())
{
    setOpaque(true);
    setWantsKeyboardFocus(false);
}

void FrameViewComponent::setSamples(const std::vector<float> &samples)
{
    setSamples(std::make_shared<const std::vector<float>>(samples));
}

void FrameViewComponent::setSamples(std::vector<float> &&samples)
{
    setSamples(std::make_shared<const std::vector<float>>(std::move(samples)));
}

void FrameViewComponent::setSamples(std::shared_ptr<const std::vector<float>> samples)
{
    setOverviewSummary(samples != nullptr ? std::make_shared<const MinMaxPyramid>(std::move(samples)) : nullptr);
}

void FrameViewComponent::setOverviewSummary(std::shared_ptr<const MinMaxPyramid> overview)
{
    overviewSummary_ = std::move(overview);
    updateVirtualWidth();
    scheduleRepaint();
}

void FrameViewComponent::setBoundaries(const std::vector<int> &boundaries)
{
    boundaries_ = boundaries;
    std::sort(boundaries_.begin(), boundaries_.end());
    boundaries_.erase(std::unique(boundaries_.begin(), boundaries_.end()), boundaries_.end());
    scheduleRepaint();
}

void FrameViewComponent::setSampleRate(const float sampleRate) noexcept
{
    sampleRate_ = std::max(core::constants::kZeroFloat, sampleRate);
}

void FrameViewComponent::clear()
{
    boundaries_.clear();
    overviewSummary_.reset();
    regionSelection_.reset();
    sampleRate_ = core::constants::kZeroFloat;
    zoomLevel_ = kZoomDefault;
    scrollOffset_ = kScrollOffsetMin;
    dragStartScrollOffset_ = kScrollOffsetMin;
    virtualWidthPixels_ = kScrollOffsetMin;
    scheduleRepaint();
}

void FrameViewComponent::setRegionSelection(const RegionSelection &selection)
{
    auto normalized = selection;
    if (lockedRegionLengthSamples_.has_value() && selection.enabled)
    {
        normalized = applyLockedRegionLength(selection, true);
    }
    const auto clamped = clampRegionSelection(normalized);
    if (regionSelection_.has_value() &&
        regionSelection_->startSample == clamped.startSample &&
        regionSelection_->endSample == clamped.endSample &&
        regionSelection_->enabled == clamped.enabled)
    {
        return;
    }
    regionSelection_ = clamped;
    scheduleRepaint();
}

void FrameViewComponent::clearRegionSelection()
{
    if (!regionSelection_.has_value())
    {
        return;
    }
    regionSelection_.reset();
    scheduleRepaint();
}

void FrameViewComponent::setRegionLengthLockSamples(std::optional<int> lockedLengthSamples) noexcept
{
    if (lockedLengthSamples.has_value())
    {
        lockedLengthSamples = std::max(kIndexStep, *lockedLengthSamples);
    }

    if (lockedRegionLengthSamples_ == lockedLengthSamples)
    {
        return;
    }

    lockedRegionLengthSamples_ = lockedLengthSamples;
    if (regionSelection_.has_value() && regionSelection_->enabled && lockedRegionLengthSamples_.has_value())
    {
        regionSelection_ = clampRegionSelection(applyLockedRegionLength(*regionSelection_, true));
        publishRegionSelection();
    }
    scheduleRepaint();
}

void FrameViewComponent::setRegionSelectionChangeCallback(std::function<void(const RegionSelection &)> callback)
{
    regionSelectionChangeCallback_ = std::move(callback);
}

void FrameViewComponent::setBoundaryEditingEnabled(const bool enabled) noexcept
{
    if (boundaryEditingEnabled_ == enabled)
    {
        return;
    }
    boundaryEditingEnabled_ = enabled;
    draggedBoundaryIndex_ = kNoBoundaryHit;
}

void FrameViewComponent::setBoundaryEditMinSpacingSamples(const int minSpacingSamples) noexcept
{
    boundaryEditMinSpacingSamples_ = std::max(kIndexStep, minSpacingSamples);
}

void FrameViewComponent::setBoundarySnapToZeroCrossingEnabled(const bool enabled) noexcept
{
    boundarySnapToZeroCrossingEnabled_ = enabled;
}

void FrameViewComponent::setBoundaryChangeCallback(std::function<void(const std::vector<int> &)> callback)
{
    boundaryChangeCallback_ = std::move(callback);
}

void FrameViewComponent::setBoundaryDragEndedCallback(std::function<void()> callback)
{
    boundaryDragEndedCallback_ = std::move(callback);
}

bool FrameViewComponent::moveBoundaryToSample(const size_t boundaryIndex, const int sampleIndex)
{
    if (boundaryIndex >= boundaries_.size())
    {
        return false;
    }

    auto targetSample = sampleIndex;
    if (boundarySnapToZeroCrossingEnabled_)
    {
        targetSample = snapBoundarySampleToZeroCrossing(targetSample);
    }
    const auto clamped = clampBoundarySample(static_cast<int>(boundaryIndex), targetSample);
    if (boundaries_[boundaryIndex] == clamped)
    {
        return false;
    }

    boundaries_[boundaryIndex] = clamped;
    publishBoundaryChange();
    scheduleRepaint();
    return true;
}

void FrameViewComponent::setZoomLevel(const float zoom)
{
    const auto clampedZoom = std::clamp(zoom, kZoomMin, kZoomMax);
    if (clampedZoom == zoomLevel_)
    {
        return;
    }

    zoomLevel_ = clampedZoom;
    updateVirtualWidth();
    scheduleRepaint();
}

void FrameViewComponent::zoomStep(const bool zoomIn)
{
    const auto centerSample = pixelToSample(getWidth() / 2);
    setZoomLevel(zoomIn ? zoomLevel_ * kZoomStep : zoomLevel_ / kZoomStep);
    centerOnSample(centerSample);
}

void FrameViewComponent::setScrollOffset(const int offset)
{
    const auto maxOffset = std::max(kScrollOffsetMin, totalWidth() - getWidth() + kVirtualWidthMargin);
    const auto clampedOffset = std::clamp(offset, kScrollOffsetMin, maxOffset);
    if (clampedOffset == scrollOffset_)
    {
        return;
    }

    scrollOffset_ = clampedOffset;
    scheduleRepaint();
}

void FrameViewComponent::centerOnSample(const int sampleIndex)
{
    setScrollOffset(sampleToPixel(sampleIndex) - getWidth() / 2);
}

void FrameViewComponent::fitSampleRange(const int startSample, const int endSample)
{
    if (samples().empty() || getWidth() <= 0)
    {
        return;
    }

    const auto clampedStart =
        std::clamp(startSample, kScrollOffsetMin, static_cast<int>(samples().size()) - kIndexStep);
    const auto clampedEnd = std::clamp(endSample, clampedStart + kIndexStep, static_cast<int>(samples().size()));
    const auto rangeLength = clampedEnd - clampedStart;
    setZoomLevel(static_cast<float>(getWidth()) / static_cast<float>(rangeLength));
    setScrollOffset(sampleToPixel(clampedStart));
}

void FrameViewComponent::resetViewport()
{
    zoomLevel_ = kZoomDefault;
    scrollOffset_ = kScrollOffsetMin;
    updateVirtualWidth();
    scheduleRepaint();
}

float FrameViewComponent::zoomLevel() const noexcept { return zoomLevel_; }
int FrameViewComponent::scrollOffset() const noexcept { return scrollOffset_; }
int FrameViewComponent::totalWidth() const noexcept { return virtualWidthPixels_; }
int FrameViewComponent::sampleCount() const noexcept { return static_cast<int>(samples().size()); }
float FrameViewComponent::sampleRate() const noexcept { return sampleRate_; }
std::shared_ptr<const std::vector<float>> FrameViewComponent::sampleSnapshot() const noexcept
{
    return overviewSummary_ ? overviewSummary_->samples() : nullptr;
}
const std::vector<int> &FrameViewComponent::boundaries() const noexcept { return boundaries_; }

const std::vector<float> &FrameViewComponent::samples() const noexcept
{
    static const std::vector<float> emptySamples;
    return overviewSummary_ && overviewSummary_->samples() ? *overviewSummary_->samples() : emptySamples;
}

int FrameViewComponent::snapBoundarySampleToZeroCrossing(const std::span<const float> samples,
                                                         const int requestedSample) noexcept
{
    return nearestZeroCrossing(samples, requestedSample);
}

int FrameViewComponent::hitTestBoundary(const int pixelX) const
{
    if (boundaries_.empty() || pixelX < kScrollOffsetMin || pixelX >= getWidth())
    {
        return kNoBoundaryHit;
    }

    const auto sampleIndex = pixelToSample(pixelX);
    constexpr float kHitTestZoomFloor = 1.0f;
    const auto hitThreshold = std::max(kMinHitThresholdSamples, static_cast<int>(std::ceil(
                                            static_cast<float>(kBoundaryHitThresholdPixels) /
                                            std::max(zoomLevel_, kHitTestZoomFloor))));
    const auto it = std::lower_bound(boundaries_.begin(), boundaries_.end(), sampleIndex);

    if (it == boundaries_.begin())
    {
        return std::abs(*it - sampleIndex) <= hitThreshold ? kFirstIndex : kNoBoundaryHit;
    }
    if (it == boundaries_.end())
    {
        const auto index = static_cast<int>(boundaries_.size()) - kIndexStep;
        return std::abs(boundaries_[static_cast<size_t>(index)] - sampleIndex) <= hitThreshold ? index : kNoBoundaryHit;
    }

    const auto rightIndex = static_cast<int>(it - boundaries_.begin());
    const auto leftIndex = rightIndex - kIndexStep;
    const auto leftDistance = std::abs(boundaries_[static_cast<size_t>(leftIndex)] - sampleIndex);
    const auto rightDistance = std::abs(boundaries_[static_cast<size_t>(rightIndex)] - sampleIndex);
    const auto chosenIndex = leftDistance <= rightDistance ? leftIndex : rightIndex;
    const auto chosenDistance = std::min(leftDistance, rightDistance);
    return chosenDistance <= hitThreshold ? chosenIndex : kNoBoundaryHit;
}

void FrameViewComponent::restoreViewport(const FrameViewViewport &viewport)
{
    zoomLevel_ = std::clamp(viewport.zoomLevel, kZoomMin, kZoomMax);
    scrollOffset_ = clampPositive(viewport.scrollOffset);
    updateVirtualWidth();
    scheduleRepaint();
}

void FrameViewComponent::paint(juce::Graphics &g)
{
    const auto bounds = getLocalBounds();
    const auto width = bounds.getWidth();
    const auto height = bounds.getHeight();

    g.fillAll(kBackgroundColour);

    if (samples().empty() || width <= 0 || height <= 0)
    {
        g.setColour(kLabelColour);
        g.setFont(static_cast<float>(kEmptyLabelFontHeight));
        g.drawText(kNoWaveformText, bounds, juce::Justification::centred, true);
        return;
    }

    const auto centerY = static_cast<float>(kWaveformInsetTop) +
                         (static_cast<float>(height - kWaveformInsetTop - kWaveformInsetBottom) * 0.5f);
    g.setColour(kCenterLineColour);
    g.drawHorizontalLine(static_cast<int>(centerY), core::constants::kZeroFloat, static_cast<float>(width));

    drawWaveform(g, width, height);
    drawRegionSelection(g, width, height);
    drawBoundaries(g, width, height);
    drawBoundaryLabels(g, width);
}

void FrameViewComponent::resized()
{
    clampScrollOffset();
}

void FrameViewComponent::mouseDown(const juce::MouseEvent &event)
{
    if (boundaryEditingEnabled_)
    {
        draggedBoundaryIndex_ = event.mods.isLeftButtonDown()
                                    ? hitTestBoundary(static_cast<int>(std::round(event.position.x)))
                                    : kNoBoundaryHit;
        return;
    }

    draggingRegionStart_ = false;
    draggingRegionEnd_ = false;
    if (regionSelection_.has_value())
    {
        const auto handle = hitTestRegionHandle(static_cast<int>(std::round(event.position.x)));
        if (handle == kRegionHandleStart)
        {
            draggingRegionStart_ = true;
            return;
        }
        if (handle == kRegionHandleEnd)
        {
            draggingRegionEnd_ = true;
            return;
        }
    }
    dragStartScrollOffset_ = scrollOffset_;
}

void FrameViewComponent::mouseDrag(const juce::MouseEvent &event)
{
    if (boundaryEditingEnabled_)
    {
        if (draggedBoundaryIndex_ >= kFirstIndex)
        {
            static_cast<void>(moveBoundaryToSample(static_cast<size_t>(draggedBoundaryIndex_),
                                                   pixelToSample(static_cast<int>(std::round(event.position.x)))));
        }
        return;
    }

    if ((draggingRegionStart_ || draggingRegionEnd_) && regionSelection_.has_value())
    {
        auto updated = *regionSelection_;
        const auto sample = pixelToSample(static_cast<int>(std::round(event.position.x)));
        const auto lockActive = lockedRegionLengthSamples_.has_value() && updated.enabled;
        if (draggingRegionStart_ && !lockActive)
        {
            updated.startSample = sample;
        }
        if (draggingRegionEnd_ && !lockActive)
        {
            updated.endSample = sample + kIndexStep;
        }
        if (lockActive)
        {
            if (draggingRegionStart_)
            {
                updated.startSample = sample;
            }
            if (draggingRegionEnd_)
            {
                updated.endSample = sample + kIndexStep;
            }
            updated = applyLockedRegionLength(updated, draggingRegionStart_);
        }
        updated = clampRegionSelection(updated);
        if (updated.startSample != regionSelection_->startSample ||
            updated.endSample != regionSelection_->endSample ||
            updated.enabled != regionSelection_->enabled)
        {
            regionSelection_ = updated;
            publishRegionSelection();
        }
        scheduleRepaint();
        return;
    }

    if (std::abs(event.getDistanceFromDragStartX()) < kMouseDragThresholdPixels)
    {
        return;
    }

    setScrollOffset(dragStartScrollOffset_ - event.getDistanceFromDragStartX());
}

void FrameViewComponent::mouseUp(const juce::MouseEvent &)
{
    const auto boundaryDragEnded = draggedBoundaryIndex_ >= kFirstIndex;
    draggedBoundaryIndex_ = kNoBoundaryHit;
    draggingRegionStart_ = false;
    draggingRegionEnd_ = false;
    if (boundaryDragEnded && boundaryDragEndedCallback_)
    {
        boundaryDragEndedCallback_();
    }
}

void FrameViewComponent::mouseWheelMove(const juce::MouseEvent &event, const juce::MouseWheelDetails &wheel)
{
    if (samples().empty())
    {
        return;
    }

    const auto zoomByModifier = event.mods.isCtrlDown() && std::abs(wheel.deltaY) > core::constants::kZeroFloat;
    const auto useHorizontalForZoom = std::abs(wheel.deltaX) > std::abs(wheel.deltaY);
    const auto zoomRequested = zoomByModifier || useHorizontalForZoom;
    if (zoomRequested)
    {
        const auto cursorX = juce::jlimit(kScrollOffsetMin,
                                          std::max(kScrollOffsetMin, getWidth() - kIndexStep),
                                          static_cast<int>(event.position.x));
        const auto anchorSample = pixelToSample(cursorX);
        const auto zoomAxis = zoomByModifier ? wheel.deltaY : wheel.deltaX;
        const auto zoomDelta = zoomAxis >= core::constants::kZeroFloat ? kZoomStep : (1.0f / kZoomStep);
        setZoomLevel(zoomLevel_ * zoomDelta);
        const auto anchorOffset = static_cast<int>(std::round(static_cast<float>(anchorSample) * zoomLevel_)) - cursorX;
        setScrollOffset(anchorOffset);
        return;
    }

    const auto scrollDelta = static_cast<int>(std::round(wheel.deltaY * static_cast<float>(kScrollStepPixels)));
    setScrollOffset(scrollOffset_ - scrollDelta);
}

void FrameViewComponent::timerCallback()
{
    stopTimer();
    lastRepaintAt_ = std::chrono::steady_clock::now();
    repaint();
}

void FrameViewComponent::updateVirtualWidth()
{
    virtualWidthPixels_ = clampVirtualWidth(samples().size(), zoomLevel_);
    clampScrollOffset();
}

void FrameViewComponent::clampScrollOffset()
{
    const auto maxOffset = std::max(kScrollOffsetMin, totalWidth() - getWidth() + kVirtualWidthMargin);
    scrollOffset_ = std::clamp(scrollOffset_, kScrollOffsetMin, maxOffset);
}

int FrameViewComponent::sampleToPixel(const int sampleIndex) const noexcept
{
    return static_cast<int>(std::round(static_cast<float>(sampleIndex) * zoomLevel_));
}

int FrameViewComponent::pixelToSample(const int pixelX) const noexcept
{
    const auto sourcePixel = static_cast<float>(pixelX + scrollOffset_);
    return std::clamp(static_cast<int>(std::floor(sourcePixel / std::max(zoomLevel_, kZoomMin))),
                      kScrollOffsetMin, std::max(kScrollOffsetMin, static_cast<int>(samples().size()) - kIndexStep));
}

float FrameViewComponent::sampleValueToY(const float value, const int height) const noexcept
{
    const auto top = static_cast<float>(kWaveformInsetTop);
    const auto bottom = static_cast<float>(height - kWaveformInsetBottom);
    const auto span = std::max(static_cast<float>(kMinWaveformSpanPixels), bottom - top);
    const auto clamped = std::clamp(value, kSampleValueMin, kSampleValueMax);
    return top + ((kSampleValueMax - clamped) * kHalfScale * span);
}

void FrameViewComponent::drawWaveform(juce::Graphics &g, const int width, const int height)
{
    g.setColour(kWaveformColour);
    if (zoomLevel_ >= kSampleDetailZoom)
    {
        drawSampleTrace(g, width, height);
        return;
    }

    if (overviewSummary_ == nullptr)
    {
        return;
    }

    const auto sampleTotal = static_cast<int>(samples().size());
    const auto zoom = static_cast<double>(zoomLevel_);
    const auto visibleWidth = std::min(width, totalWidth() - scrollOffset_);
    for (int screenX = 0; screenX < visibleWidth; ++screenX)
    {
        const auto pixel = static_cast<double>(scrollOffset_) + static_cast<double>(screenX);
        const auto first = std::clamp(static_cast<int>(std::floor(pixel / zoom)), kScrollOffsetMin,
                                      sampleTotal - kIndexStep);
        const auto last = std::clamp(static_cast<int>(std::ceil((pixel + 1.0) / zoom)), first + kIndexStep,
                                     sampleTotal);
        const auto point = overviewSummary_->query(static_cast<size_t>(first), static_cast<size_t>(last));
        const auto minValue = point.minValue;
        const auto maxValue = point.maxValue;
        const auto top = sampleValueToY(maxValue, height);
        const auto bottom = sampleValueToY(minValue, height);
        g.fillRect(static_cast<float>(screenX), top, 1.0f, std::max(1.0f, bottom - top));
    }
}

void FrameViewComponent::drawSampleTrace(juce::Graphics &g, const int width, const int height) const
{
    const auto zoom = static_cast<double>(zoomLevel_);
    const auto first = std::min(static_cast<size_t>(scrollOffset_ / zoom), samples().size() - 1);
    const auto last = std::min(static_cast<size_t>(std::ceil((static_cast<double>(scrollOffset_) + width) / zoom)),
                               samples().size() - 1);
    const auto pointForSample = [&](const size_t index) {
        return juce::Point<float>{static_cast<float>(static_cast<double>(index) * zoom - scrollOffset_),
                                  sampleValueToY(samples()[index], height)};
    };

    const auto start = pointForSample(first);
    if (first == last)
    {
        g.fillRect(start.x, start.y, 1.0f, 1.0f);
        return;
    }

    juce::Path trace;
    trace.startNewSubPath(start);
    for (auto index = first + 1; index <= last; ++index)
    {
        trace.lineTo(pointForSample(index));
    }
    g.strokePath(trace, juce::PathStrokeType(1.0f));
}

void FrameViewComponent::drawRegionSelection(juce::Graphics &g, const int width, const int height)
{
    if (!regionSelection_.has_value() || width <= 0 || height <= 0)
    {
        return;
    }

    const auto clamped = clampRegionSelection(*regionSelection_);
    const auto startX = sampleToPixel(clamped.startSample) - scrollOffset_;
    const auto endX = sampleToPixel(clamped.endSample) - scrollOffset_;
    const auto drawTop = kWaveformInsetTop;
    const auto drawBottom = std::max(drawTop, height - kBoundaryLabelInset);
    const auto drawHeight = std::max(1, drawBottom - drawTop);
    g.setColour(kRegionEdgeColour);
    if (startX >= -kBoundaryMarkerWidth && startX <= width + kBoundaryMarkerWidth)
    {
        g.fillRect(startX - (kRegionEdgeThicknessPixels / 2), drawTop, kRegionEdgeThicknessPixels, drawHeight);
        g.fillRect(startX - kRegionHandleHalfWidthPixels, drawTop, (kRegionHandleHalfWidthPixels * 2) + 1,
                   kRegionHandleHeightPixels);
    }
    if (endX >= -kBoundaryMarkerWidth && endX <= width + kBoundaryMarkerWidth)
    {
        g.fillRect(endX - (kRegionEdgeThicknessPixels / 2), drawTop, kRegionEdgeThicknessPixels, drawHeight);
        g.fillRect(endX - kRegionHandleHalfWidthPixels, drawTop, (kRegionHandleHalfWidthPixels * 2) + 1,
                   kRegionHandleHeightPixels);
    }
}

void FrameViewComponent::drawBoundaries(juce::Graphics &g, const int width, const int height)
{
    if (boundaries_.empty())
    {
        return;
    }

    g.setColour(kBoundaryColour);
    const auto drawTop = kWaveformInsetTop;
    const auto drawBottom = std::max(drawTop, height - kBoundaryLabelInset);
    const auto drawHeight = std::max(1, drawBottom - drawTop);
    for (const auto boundary : boundaries_)
    {
        const auto screenX = sampleToPixel(boundary) - scrollOffset_;
        if (screenX < -kBoundaryMarkerWidth || screenX > width + kBoundaryMarkerWidth)
        {
            continue;
        }
        g.fillRect(screenX - (kBoundaryLineThicknessPixels / 2), drawTop, kBoundaryLineThicknessPixels, drawHeight);
        g.fillRect(screenX - kBoundaryHandleHalfWidthPixels, drawTop,
                   (kBoundaryHandleHalfWidthPixels * 2) + 1, kBoundaryHandleHeightPixels);
    }
}

void FrameViewComponent::drawBoundaryLabels(juce::Graphics &g, const int width)
{
    if (boundaries_.size() < static_cast<size_t>(kIndexStep + 1))
    {
        return;
    }

    g.setColour(kLabelColour);
    g.setFont(static_cast<float>(kBoundaryLabelFontHeight));
    int lastLabelX = -kBoundaryLabelMinSpacing;
    for (size_t i = 0; i < boundaries_.size(); ++i)
    {
        const auto screenX = sampleToPixel(boundaries_[i]) - scrollOffset_;
        if (screenX < kScrollOffsetMin || screenX >= width)
        {
            continue;
        }
        if (screenX - lastLabelX < kBoundaryLabelMinSpacing)
        {
            continue;
        }

        const juce::String label = "C" + juce::String(static_cast<int>(i + static_cast<size_t>(kIndexStep)));
        g.drawText(label, screenX + kBoundaryLabelInset, kBoundaryLabelInset, kBoundaryLabelWidth,
                   kBoundaryLabelHeight, juce::Justification::left, true);
        lastLabelX = screenX;
    }
}

RegionSelection FrameViewComponent::clampRegionSelection(const RegionSelection &selection) const noexcept
{
    RegionSelection clamped = selection;
    const auto count = static_cast<int>(samples().size());
    if (count <= 0)
    {
        clamped.startSample = kScrollOffsetMin;
        clamped.endSample = kScrollOffsetMin;
        clamped.enabled = false;
        return clamped;
    }

    clamped.startSample = std::clamp(clamped.startSample, kScrollOffsetMin, count - kIndexStep);
    clamped.endSample = std::clamp(clamped.endSample, clamped.startSample + kIndexStep, count);
    return clamped;
}

RegionSelection FrameViewComponent::applyLockedRegionLength(const RegionSelection &selection,
                                                            const bool anchorStart) const noexcept
{
    if (!lockedRegionLengthSamples_.has_value())
    {
        return selection;
    }

    RegionSelection locked = selection;
    const auto count = static_cast<int>(samples().size());
    if (count <= 0)
    {
        locked.startSample = 0;
        locked.endSample = 0;
        locked.enabled = false;
        return locked;
    }

    const auto lockedLength = std::clamp(*lockedRegionLengthSamples_, kIndexStep, count);
    if (anchorStart)
    {
        locked.startSample = std::clamp(locked.startSample, 0, count - lockedLength);
        locked.endSample = locked.startSample + lockedLength;
        return locked;
    }

    locked.endSample = std::clamp(locked.endSample, lockedLength, count);
    locked.startSample = locked.endSample - lockedLength;
    return locked;
}

int FrameViewComponent::snapBoundarySampleToZeroCrossing(const int requestedSample) const noexcept
{
    return nearestZeroCrossing(samples(), requestedSample);
}

int FrameViewComponent::clampBoundarySample(const int boundaryIndex, const int requestedSample) const noexcept
{
    if (boundaryIndex < kFirstIndex || static_cast<size_t>(boundaryIndex) >= boundaries_.size())
    {
        return requestedSample;
    }

    const auto sampleLimit = static_cast<int>(samples().size());
    const auto hasLeftNeighbor = boundaryIndex > kFirstIndex;
    const auto hasRightNeighbor = static_cast<size_t>(boundaryIndex + kIndexStep) < boundaries_.size();
    const auto lower = hasLeftNeighbor
                           ? boundaries_[static_cast<size_t>(boundaryIndex - kIndexStep)] + boundaryEditMinSpacingSamples_
                           : kScrollOffsetMin;
    const auto upper = hasRightNeighbor
                           ? boundaries_[static_cast<size_t>(boundaryIndex + kIndexStep)] - boundaryEditMinSpacingSamples_
                           : sampleLimit;
    if (lower > upper)
    {
        return boundaries_[static_cast<size_t>(boundaryIndex)];
    }
    return std::clamp(requestedSample, lower, upper);
}

int FrameViewComponent::hitTestRegionHandle(const int pixelX) const noexcept
{
    if (!regionSelection_.has_value())
    {
        return kRegionHandleNone;
    }

    const auto clamped = clampRegionSelection(*regionSelection_);
    const auto startX = sampleToPixel(clamped.startSample) - scrollOffset_;
    const auto endX = sampleToPixel(clamped.endSample) - scrollOffset_;
    const auto startDistance = std::abs(startX - pixelX);
    const auto endDistance = std::abs(endX - pixelX);
    if (startDistance <= kRegionHandleHalfWidthPixels && startDistance <= endDistance)
    {
        return kRegionHandleStart;
    }
    if (endDistance <= kRegionHandleHalfWidthPixels)
    {
        return kRegionHandleEnd;
    }
    return kRegionHandleNone;
}

void FrameViewComponent::publishRegionSelection()
{
    if (!regionSelection_.has_value() || !regionSelectionChangeCallback_)
    {
        return;
    }
    regionSelectionChangeCallback_(*regionSelection_);
}

void FrameViewComponent::publishBoundaryChange()
{
    if (!boundaryChangeCallback_)
    {
        return;
    }
    boundaryChangeCallback_(boundaries_);
}

void FrameViewComponent::scheduleRepaint()
{
    if (juce::MessageManager::getInstanceWithoutCreating() == nullptr)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastRepaintAt_).count();
    if (elapsed >= kRepaintIntervalMs)
    {
        stopTimer();
        lastRepaintAt_ = now;
        repaint();
        return;
    }

    if (!isTimerRunning())
    {
        const auto delayMs = std::max(kDefaultTimerDelayMs, kRepaintIntervalMs - static_cast<int>(elapsed));
        startTimer(delayMs);
    }
}

}
