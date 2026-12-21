// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_PREVIEW_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_PREVIEW_TYPES_H

#include <string>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

struct PreviewDeviceInfo
{
    std::string preferredDeviceId{core::constants::kSystemOutputDeviceId};
    float deviceSampleRate{0.0f};
    int underruns{0};
    int reopenAttempts{0};
    float gainDb{core::constants::kPreviewDefaultGainDb};
    bool active{false};
    bool muted{false};
    std::string runtimeMessage;
};

}

#endif
