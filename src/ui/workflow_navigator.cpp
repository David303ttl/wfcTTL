// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_navigator.h"

namespace david303ttl::wfcTTL::ui {

bool WorkflowNavigator::canEnterTab(const WorkflowTab tab,
                                    const TabEligibility &eligibility) const noexcept
{
    switch (tab)
    {
    case WorkflowTab::Import:
    case WorkflowTab::CycleLibrary:
        return true;
    case WorkflowTab::DetectAnalyze:
        return eligibility.hasSource;
    case WorkflowTab::ChainExport:
        return eligibility.hasDetectionResults || eligibility.hasChainContent;
    }

    return false;
}

bool WorkflowNavigator::selectTab(const WorkflowTab tab,
                                  const TabEligibility &eligibility,
                                  WorkflowTab& currentTab) const noexcept
{
    if (!canEnterTab(tab, eligibility))
    {
        return false;
    }

    currentTab = tab;
    return true;
}

}
