// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_viewport_manager.h"

#include <algorithm>

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr float kViewportZoomMin = 1.0f;
constexpr float kViewportZoomMax = 100.0f;
constexpr int kScrollOffsetMin = 0;

[[nodiscard]] FrameViewViewportState normalizeViewport(const FrameViewViewportState& viewport) noexcept
{
    return FrameViewViewportState{
        std::clamp(viewport.zoomLevel, kViewportZoomMin, kViewportZoomMax),
        std::max(kScrollOffsetMin, viewport.scrollOffset)};
}

}

void WorkflowViewportManager::setDetectViewport(const FrameViewViewportState& viewport) noexcept
{
    detectViewport_ = normalizeViewport(viewport);
}

void WorkflowViewportManager::setLibraryViewport(const FrameViewViewportState& viewport) noexcept
{
    libraryViewport_ = normalizeViewport(viewport);
}

void WorkflowViewportManager::setExportViewport(const FrameViewViewportState& viewport) noexcept
{
    exportViewport_ = normalizeViewport(viewport);
}

void WorkflowViewportManager::resetFrameViewViewports() noexcept
{
    setDetectViewport(FrameViewViewportState{kViewportZoomMin, kScrollOffsetMin});
    setLibraryViewport(FrameViewViewportState{kViewportZoomMin, kScrollOffsetMin});
    setExportViewport(FrameViewViewportState{kViewportZoomMin, kScrollOffsetMin});
}

FrameViewViewportState WorkflowViewportManager::detectViewport() const noexcept { return detectViewport_; }
FrameViewViewportState WorkflowViewportManager::libraryViewport() const noexcept { return libraryViewport_; }
FrameViewViewportState WorkflowViewportManager::exportViewport() const noexcept { return exportViewport_; }

}
