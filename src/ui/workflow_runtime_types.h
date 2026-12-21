// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_RUNTIME_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_RUNTIME_TYPES_H

#include <string>

namespace david303ttl::wfcTTL::ui {

enum class RuntimeState
{
    Idle,
    Running,
    Canceling
};

struct WorkflowStatus
{
    RuntimeState runtimeState{RuntimeState::Idle};
    std::string statusLine;
    std::string detailLine;
    std::string importGuidance;
    std::string detectGuidance;
    std::string libraryGuidance;
    std::string exportGuidance;
};

}

#endif
