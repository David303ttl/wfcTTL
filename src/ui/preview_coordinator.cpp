// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/preview_coordinator.h"
#include "ui/workflow_ports/workflow_runtime_port.h"

#include <algorithm>
#include <utility>

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr char kPreviewOutputUnavailablePrefix[] = "Preview output unavailable: ";
}

PreviewCoordinator::PreviewCoordinator(IWorkflowRuntimePort &runtime, const app::HostAudio hostAudio,
                                       app::PreviewController::DeviceDisconnectHandler onDisconnect)
    : runtime_(runtime), controller_(hostAudio)
{
    controller_.setDeviceDisconnectHandler(std::move(onDisconnect));
}

bool PreviewCoordinator::startPlayback(app::PreviewRequest request)
{
    const auto &preview = runtime_.preview();
    std::string error;
    if (!controller_.startPlayback(std::move(request), preview.gainDb, preview.muted, error))
    {
        runtime_.previewDeviceDisconnected(kPreviewOutputUnavailablePrefix + error);
        return false;
    }
    return true;
}

void PreviewCoordinator::stopPlayback()
{
    controller_.stopPlayback();
}

void PreviewCoordinator::updateGainMute()
{
    const auto &preview = runtime_.preview();
    controller_.setGainDb(preview.gainDb);
    controller_.setMuted(preview.muted);
}

void PreviewCoordinator::refreshOutputDeviceList()
{
    devices_ = controller_.outputDevices();
}

int PreviewCoordinator::itemForDevice(const std::span<const app::PreviewDeviceOption> devices,
                                      const std::string &deviceId)
{
    if (deviceId == core::constants::kSystemOutputDeviceId)
    {
        return kSystemOutputItemId;
    }
    const auto it = std::ranges::find(devices, deviceId, &app::PreviewDeviceOption::deviceId);
    return it == devices.end() ? kUnavailableOutputItemId
                               : kFirstHardwareItemId + static_cast<int>(it - devices.begin());
}

bool PreviewCoordinator::restoreOutputDevice(const std::string &preferredId)
{
    const auto deviceId = preferredId.empty() ? core::constants::kSystemOutputDeviceId : preferredId;
    std::string error;
    if (!controller_.initialize(error))
    {
        static_cast<void>(runtime_.applyPreviewDevice(deviceId, controller_.currentDeviceSampleRate()));
        runtime_.previewDeviceDisconnected(kPreviewOutputUnavailablePrefix + error);
        return false;
    }
    refreshOutputDeviceList();
    if (!runtime_.applyPreviewDevice(deviceId, controller_.currentDeviceSampleRate()))
    {
        return false;
    }
    const auto item = itemForDevice(devices_, deviceId);
    return item == kSystemOutputItemId || (item != kUnavailableOutputItemId && applySelectedOutput(item));
}

bool PreviewCoordinator::applySelectedOutput(const int itemId)
{
    if (runtime_.runtimeState() != RuntimeState::Idle || itemId < kSystemOutputItemId)
    {
        return false;
    }
    std::string deviceId = core::constants::kSystemOutputDeviceId;
    if (itemId != kSystemOutputItemId)
    {
        const auto index = static_cast<size_t>(itemId - kFirstHardwareItemId);
        if (index >= devices_.size())
        {
            return false;
        }
        deviceId = devices_[index].deviceId;
    }
    std::string error;
    runtime_.incrementPreviewReopenAttempts();
    if (!controller_.setOutputDevice(deviceId, error))
    {
        runtime_.previewDeviceDisconnected(kPreviewOutputUnavailablePrefix + error);
        return false;
    }
    refreshOutputDeviceList();
    return runtime_.applyPreviewDevice(deviceId, controller_.currentDeviceSampleRate());
}

}
