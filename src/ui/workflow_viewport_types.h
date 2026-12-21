// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_VIEWPORT_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_VIEWPORT_TYPES_H

#include <filesystem>
#include <string>

namespace david303ttl::wfcTTL::ui {

struct FrameViewViewportState
{
    float zoomLevel{1.0f};
    int scrollOffset{0};
};

struct CrashNotice
{
    std::string crashId;
    std::string timestamp;
    std::string causeSummary;
    std::filesystem::path diagnosticsPath;
    bool dismissed{false};
};

}

#endif
