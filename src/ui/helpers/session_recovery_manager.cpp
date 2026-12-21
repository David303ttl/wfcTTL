// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/session_recovery_manager.h"

namespace david303ttl::wfcTTL::ui::helpers {

namespace {
constexpr auto kSessionRecoveryPersistInterval = std::chrono::seconds(60);
}

void SessionRecoveryManager::maybePersistSessionRecoverySnapshot(const SessionRecoveryContext &context, const bool force)
{
    if (context.lastPersistAt == nullptr || !context.buildSnapshot || !context.persistSnapshot)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto hasPersistedBefore = *context.lastPersistAt != std::chrono::steady_clock::time_point{};
    if (!force && hasPersistedBefore && (now - *context.lastPersistAt) < kSessionRecoveryPersistInterval)
    {
        return;
    }

    if (context.persistSnapshot(context.buildSnapshot()))
    {
        *context.lastPersistAt = now;
    }
}

}
