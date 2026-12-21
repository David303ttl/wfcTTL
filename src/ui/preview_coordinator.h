// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_PREVIEW_COORDINATOR_H
#define DAVID303TTL_WFCTTL_UI_PREVIEW_COORDINATOR_H

#include <span>
#include <string>
#include <vector>

#include "app/preview_controller.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowRuntimePort;

class PreviewCoordinator
{
  public:
    static constexpr int kUnavailableOutputItemId = 0;
    static constexpr int kSystemOutputItemId = 1;
    static constexpr int kFirstHardwareItemId = kSystemOutputItemId + 1;

    PreviewCoordinator(IWorkflowRuntimePort &runtime, app::HostAudio hostAudio,
                       app::PreviewController::DeviceDisconnectHandler onDisconnect);

    [[nodiscard]] bool startPlayback(app::PreviewRequest request);
    void stopPlayback();
    void updateGainMute();
    void refreshOutputDeviceList();
    [[nodiscard]] bool restoreOutputDevice(const std::string &preferredId);
    [[nodiscard]] bool applySelectedOutput(int itemId);
    [[nodiscard]] static int itemForDevice(std::span<const app::PreviewDeviceOption> devices,
                                           const std::string &deviceId);
    [[nodiscard]] const auto &outputDevices() const noexcept { return devices_; }
    [[nodiscard]] int underrunCount() const noexcept { return controller_.underrunCount(); }

  private:
    IWorkflowRuntimePort &runtime_;
    app::PreviewController controller_;
    std::vector<app::PreviewDeviceOption> devices_;
};

}

#endif
