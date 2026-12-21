// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_RUNTIME_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_RUNTIME_PORT_H

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/error.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_preview_types.h"
#include "ui/workflow_runtime_types.h"
#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowRuntimePort
{
  public:
    virtual ~IWorkflowRuntimePort() = default;

    [[nodiscard]] virtual RuntimeState runtimeState() const noexcept = 0;
    [[nodiscard]] virtual const WorkflowStatus &status() const noexcept = 0;
    [[nodiscard]] virtual const std::optional<core::Error> &lastError() const noexcept = 0;
    [[nodiscard]] virtual const std::string &lastErrorDetail() const noexcept = 0;

    [[nodiscard]] virtual bool beginOperation(WorkerOperation operation) = 0;
    virtual void completeOperation(WorkerOperation operation, bool success,
                                   std::optional<core::ErrorCode> error = std::nullopt,
                                   std::optional<std::vector<int>> selectedCycleIds = std::nullopt,
                                   std::optional<DetectionCandidateSet> analyzedCandidates = std::nullopt,
                                   std::string errorDetail = {}) = 0;
    virtual void requestCancel() = 0;
    virtual void finishCancel() = 0;
    virtual void dismissError() noexcept = 0;

    [[nodiscard]] virtual bool startPreview() noexcept = 0;
    virtual void stopPreview() noexcept = 0;
    virtual void togglePreview() noexcept = 0;
    virtual void setPreviewGainDb(float gainDb) noexcept = 0;
    virtual void setPreviewMuted(bool muted) noexcept = 0;
    virtual void setPreviewUnderruns(int underruns) noexcept = 0;
    virtual void incrementPreviewReopenAttempts() noexcept = 0;
    [[nodiscard]] virtual bool applyPreviewDevice(const std::string &deviceId,
                                                 float deviceSampleRate) = 0;
    virtual void previewDeviceDisconnected(std::string_view message) = 0;

    [[nodiscard]] virtual const PreviewDeviceInfo &preview() const noexcept = 0;

    virtual void resetFrameViewViewports() noexcept = 0;

    [[nodiscard]] virtual bool isActionEnabled(ShortcutAction action) const noexcept = 0;
    [[nodiscard]] virtual ShortcutAction resolveShortcut(bool ctrl, bool shift, bool textInputFocused,
                                                         int keyCode) const noexcept = 0;
};

}

#endif
