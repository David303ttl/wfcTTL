// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_NAVIGATOR_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_NAVIGATOR_H

#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowNavigator
{
  public:
    struct TabEligibility
    {
        bool hasSource{false};
        bool hasDetectionResults{false};
        bool hasChainContent{false};
    };

    [[nodiscard]] bool canEnterTab(WorkflowTab tab, const TabEligibility &eligibility) const noexcept;
    [[nodiscard]] bool selectTab(WorkflowTab tab, const TabEligibility &eligibility,
                                 WorkflowTab& currentTab) const noexcept;
};

}

#endif
