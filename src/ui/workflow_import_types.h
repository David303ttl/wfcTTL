// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_TYPES_H

#include <cstdint>
#include <filesystem>

#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::ui {

struct RecentFileEntry
{
    std::filesystem::path path;
    bool available{true};
};

struct PerFileWorkflowState
{
    bool operator==(const PerFileWorkflowState &) const = default;

    std::filesystem::path sourcePath{};

    WorkingRegionSnapshot region{};

    int64_t updatedAtEpochMs{0};

    bool available{true};
};

}

#endif