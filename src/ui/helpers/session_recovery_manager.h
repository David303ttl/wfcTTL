// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_SESSION_RECOVERY_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_SESSION_RECOVERY_MANAGER_H

#include <chrono>
#include <functional>

#include "app/session_manager.h"

namespace david303ttl::wfcTTL::ui::helpers {

struct SessionRecoveryContext
{
    std::function<app::RecoverySnapshot()> buildSnapshot;
    std::function<bool(const app::RecoverySnapshot &)> persistSnapshot;
    std::chrono::steady_clock::time_point *lastPersistAt{nullptr};
};

struct SessionRecoveryManager
{
    static void maybePersistSessionRecoverySnapshot(const SessionRecoveryContext &context, bool force);
};

}

#endif
