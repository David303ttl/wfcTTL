// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_PREVIEW_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_PREVIEW_MANAGER_H

#include <string>
#include <string_view>

#include "ui/workflow_preview_types.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowPreviewManager
{
  public:
    [[nodiscard]] bool startPreview(bool runtimeIdle, int focusedCycleId) noexcept;
    void stopPreview() noexcept;
    void stopPreviewForWorker() noexcept;
    [[nodiscard]] bool togglePreview(bool runtimeIdle, int focusedCycleId) noexcept;
    void setPreviewGainDb(float gainDb) noexcept;
    void setPreviewMuted(bool muted) noexcept;
    [[nodiscard]] bool setPreviewUnderruns(int underruns) noexcept;
    void incrementPreviewReopenAttempts() noexcept;
    [[nodiscard]] bool applyPreviewDevice(bool runtimeIdle, const std::string& deviceId, float deviceSampleRate);
    void previewDeviceDisconnected(std::string_view message);

    [[nodiscard]] const PreviewDeviceInfo& preview() const noexcept;

  private:
    PreviewDeviceInfo preview_{};
};

}

#endif
