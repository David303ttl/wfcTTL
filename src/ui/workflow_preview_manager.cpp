// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_preview_manager.h"

#include <algorithm>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

bool WorkflowPreviewManager::startPreview(const bool runtimeIdle, const int focusedCycleId) noexcept
{
    if (!runtimeIdle || focusedCycleId <= core::constants::kNoCycleId)
    {
        return false;
    }

    preview_.active = true;
    preview_.runtimeMessage.clear();
    return true;
}

void WorkflowPreviewManager::stopPreview() noexcept
{
    preview_.active = false;
}

void WorkflowPreviewManager::stopPreviewForWorker() noexcept
{
    stopPreview();
}

bool WorkflowPreviewManager::togglePreview(const bool runtimeIdle, const int focusedCycleId) noexcept
{
    if (preview_.active)
    {
        stopPreview();
        return true;
    }

    return startPreview(runtimeIdle, focusedCycleId);
}

void WorkflowPreviewManager::setPreviewGainDb(const float gainDb) noexcept
{
    preview_.gainDb = std::clamp(gainDb, core::constants::kPreviewGainMinDb,
                                 core::constants::kPreviewGainMaxDb);
}

void WorkflowPreviewManager::setPreviewMuted(const bool muted) noexcept
{
    preview_.muted = muted;
}

bool WorkflowPreviewManager::setPreviewUnderruns(const int underruns) noexcept
{
    const auto clamped = std::max(core::constants::kNoCycleId, underruns);
    if (preview_.underruns == clamped)
    {
        return false;
    }
    preview_.underruns = clamped;
    return true;
}

void WorkflowPreviewManager::incrementPreviewReopenAttempts() noexcept
{
    ++preview_.reopenAttempts;
}

bool WorkflowPreviewManager::applyPreviewDevice(const bool runtimeIdle, const std::string& deviceId,
                                                const float deviceSampleRate)
{
    if (!runtimeIdle)
    {
        return false;
    }

    preview_.preferredDeviceId = deviceId;
    preview_.deviceSampleRate = deviceSampleRate;
    preview_.runtimeMessage.clear();
    return true;
}

void WorkflowPreviewManager::previewDeviceDisconnected(const std::string_view message)
{
    preview_.active = false;
    preview_.runtimeMessage = std::string(message);
}

const PreviewDeviceInfo& WorkflowPreviewManager::preview() const noexcept { return preview_; }

}
