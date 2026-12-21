// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_VIEWPORT_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_VIEWPORT_MANAGER_H

#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowViewportManager
{
  public:
    void setDetectViewport(const FrameViewViewportState& viewport) noexcept;
    void setLibraryViewport(const FrameViewViewportState& viewport) noexcept;
    void setExportViewport(const FrameViewViewportState& viewport) noexcept;
    void resetFrameViewViewports() noexcept;

    [[nodiscard]] FrameViewViewportState detectViewport() const noexcept;
    [[nodiscard]] FrameViewViewportState libraryViewport() const noexcept;
    [[nodiscard]] FrameViewViewportState exportViewport() const noexcept;

  private:
    FrameViewViewportState detectViewport_{};
    FrameViewViewportState libraryViewport_{};
    FrameViewViewportState exportViewport_{};
};

}

#endif
