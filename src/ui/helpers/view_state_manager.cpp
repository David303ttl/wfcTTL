// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/view_state_manager.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "core/constants.h"
#include "ui/frame_view.h"
#include "ui/ui_constants.h"
#include "ui/workflow_model.h"
#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui::helpers {

namespace {

[[nodiscard]] FrameViewViewportState readViewport(const FrameViewComponent &view)
{
    return FrameViewViewportState{view.zoomLevel(), view.scrollOffset()};
}

void restoreViewport(FrameViewComponent &view, const FrameViewViewportState &viewport)
{
    view.restoreViewport({viewport.zoomLevel, viewport.scrollOffset});
}

[[nodiscard]] FrameViewViewportState currentViewportForTab(const ViewUpdateContext &context,
                                                          const WorkflowTab tab)
{
    switch (tab)
    {
    case WorkflowTab::DetectAnalyze:
        if (context.detectFrameView != nullptr)
        {
            return readViewport(*context.detectFrameView);
        }
        break;
    case WorkflowTab::CycleLibrary:
        if (context.libraryFrameView != nullptr)
        {
            return readViewport(*context.libraryFrameView);
        }
        break;
    case WorkflowTab::ChainExport:
        if (context.exportFrameView != nullptr)
        {
            return readViewport(*context.exportFrameView);
        }
        break;
    case WorkflowTab::Import:
        break;
    }
    return {};
}

}

void ViewStateManager::saveCurrentViewport(ViewUpdateContext &context)
{
    if (context.workflow == nullptr)
    {
        return;
    }

    const auto currentTab = context.workflow->currentTab();
    switch (currentTab)
    {
    case WorkflowTab::DetectAnalyze:
        context.workflow->setDetectViewport(currentViewportForTab(context, WorkflowTab::DetectAnalyze));
        break;
    case WorkflowTab::CycleLibrary:
        context.workflow->setLibraryViewport(currentViewportForTab(context, WorkflowTab::CycleLibrary));
        break;
    case WorkflowTab::ChainExport:
        context.workflow->setExportViewport(currentViewportForTab(context, WorkflowTab::ChainExport));
        break;
    case WorkflowTab::Import:
        break;
    }
}

void ViewStateManager::restoreCurrentViewport(ViewUpdateContext &context)
{
    if (context.workflow == nullptr)
    {
        return;
    }

    switch (context.workflow->currentTab())
    {
    case WorkflowTab::DetectAnalyze:
        if (context.detectFrameView != nullptr)
        {
            restoreViewport(*context.detectFrameView, context.workflow->detectViewport());
        }
        break;
    case WorkflowTab::CycleLibrary:
        if (context.libraryFrameView != nullptr)
        {
            restoreViewport(*context.libraryFrameView, context.workflow->libraryViewport());
        }
        break;
    case WorkflowTab::ChainExport:
        if (context.exportFrameView != nullptr)
        {
            restoreViewport(*context.exportFrameView, context.workflow->exportViewport());
        }
        break;
    case WorkflowTab::Import:
        break;
    }
}

void ViewStateManager::updateFromAnalysis(ViewUpdateContext &context, const operations::AnalysisData &cache)
{
    if (context.workflow == nullptr)
    {
        return;
    }

    if (context.detectFrameView != nullptr)
    {
        context.detectFrameView->setOverviewSummary(cache.overview);
        context.detectFrameView->setBoundaries(cache.detection.boundaries);
        context.detectFrameView->setSampleRate(static_cast<float>(cache.input.sampleRate()));
        context.detectFrameView->setBoundaryEditMinSpacingSamples(
            ::david303ttl::wfcTTL::ui::constants::kBoundaryEditMinSpacingSamplesMin);
        context.detectFrameView->setBoundarySnapToZeroCrossingEnabled(context.detectBoundarySnapToZeroCrossingEnabled);
        context.detectFrameView->setBoundaryEditingEnabled(context.detectBoundaryEditModeEnabled);
        context.detectFrameView->resetViewport();
    }

    if (context.libraryFrameView != nullptr)
    {
        context.libraryFrameView->setOverviewSummary(cache.overview);
        context.libraryFrameView->setBoundaries(cache.detection.boundaries);
        context.libraryFrameView->setSampleRate(static_cast<float>(cache.input.sampleRate()));
        context.libraryFrameView->resetViewport();
    }

}

}
