// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/main-panel.h"

#include <utility>

#include "core/constants.h"
#include "ui/helpers/data_helpers.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr char kPreviewNoFocusedCycleMessage[] = "No focused cycle available for preview.";
}

bool MainPanel::startPreviewPlayback()
{
    auto request = helpers::DataHelpers::focusedCyclePreviewRequest(*this);
    if (!request.has_value() || !request->hasSamples())
    {
        workflow.previewDeviceDisconnected(kPreviewNoFocusedCycleMessage);
        return false;
    }

    request->preparation = workflow.exportSettings().toPackagerConfig(
        {}, {}, workflow.selectionSettings().targetCount);

    return previewCoordinator_->startPlayback(std::move(*request));
}

void MainPanel::stopPreviewPlayback()
{
    if (previewCoordinator_ != nullptr)
    {
        previewCoordinator_->stopPlayback();
    }
}

void MainPanel::refreshFocusedPreview()
{
    if (!workflow.preview().active)
    {
        return;
    }

    if (workflow.focusedCycleId() < core::constants::kMinValidCycleId || !startPreviewPlayback())
    {
        stopPreviewPlayback();
        workflow.stopPreview();
    }
}

void MainPanel::applyWorkflowHistory(const bool redo)
{
    const auto focusedSpan = [this]() {
        return workflow.effectiveCycleSpan(workflow.getCycleId(focusedAnalyzeRow()));
    };
    const auto spanBefore = focusedSpan();
    const auto focusBefore = workflow.focusedCycleId();
    if (redo ? !workflow.redo() : !workflow.undo())
    {
        return;
    }

    if (spanBefore != focusedSpan() || focusBefore != workflow.focusedCycleId())
    {
        refreshFocusedPreview();
        if (!detectBoundaryEditModeEnabledState())
        {
            refreshDetectScopeFromFocus();
        }
        refreshLibraryScopeFromFocus();
    }
    refreshView();
}

void MainPanel::updatePreviewRuntimeGainMute()
{
    if (previewCoordinator_ == nullptr)
    {
        return;
    }
    previewCoordinator_->updateGainMute();
}

void MainPanel::applySelectedPreviewOutput(const int itemId)
{
    if (!previewCoordinator_->applySelectedOutput(itemId))
    {
        return;
    }
    reloadSourceForProcessingRate();
    if (workflow.preview().active)
    {
        stopPreviewPlayback();
        if (!startPreviewPlayback())
        {
            workflow.stopPreview();
        }
    }
    persistUserSettings();
}

}
