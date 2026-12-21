// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_VIEW_STATE_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_VIEW_STATE_MANAGER_H

#include <string>

#include "ui/operations/operation_data.h"
#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {
class FrameViewComponent;
class WorkflowModel;
}

namespace david303ttl::wfcTTL::ui::helpers {

struct ViewUpdateContext
{
    WorkflowModel *workflow{nullptr};
    FrameViewComponent *detectFrameView{nullptr};
    FrameViewComponent *libraryFrameView{nullptr};
    FrameViewComponent *exportFrameView{nullptr};
    bool detectBoundaryEditModeEnabled{false};
    bool detectBoundarySnapToZeroCrossingEnabled{false};
};

struct ViewStateManager
{
    static void saveCurrentViewport(ViewUpdateContext &context);
    static void restoreCurrentViewport(ViewUpdateContext &context);
    static void updateFromAnalysis(ViewUpdateContext &context, const operations::AnalysisData &cache);
};

}

#endif
