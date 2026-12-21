// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <chrono>
#include <optional>

#include "app/session_manager.h"
#include "ui/helpers/session_recovery_manager.h"

namespace ui = david303ttl::wfcTTL::ui;

TEST_CASE("SessionRecoveryManager persists snapshots within throttle windows", "[ui][session-recovery]")
{
    using david303ttl::wfcTTL::app::RecoverySnapshot;
    using std::chrono::steady_clock;
    using ui::helpers::SessionRecoveryManager;

    ui::helpers::SessionRecoveryContext context;
    int buildCalls = 0;
    int persistCalls = 0;
    bool persistSucceeds = false;
    std::optional<RecoverySnapshot> persistedSnapshot;
    steady_clock::time_point lastPersistAt{};
    context.buildSnapshot = [&]() {
        ++buildCalls;
        RecoverySnapshot snapshot;
        snapshot.activeSource = "audio/source.wav";
        snapshot.currentTab = "import";
        return snapshot;
    };
    context.persistSnapshot = [&](const RecoverySnapshot &snapshot) {
        ++persistCalls;
        if (persistSucceeds)
        {
            persistedSnapshot = snapshot;
        }
        return persistSucceeds;
    };
    context.lastPersistAt = &lastPersistAt;

    SessionRecoveryManager::maybePersistSessionRecoverySnapshot(context, false);
    REQUIRE(buildCalls == 1);
    REQUIRE(persistCalls == 1);
    REQUIRE_FALSE(persistedSnapshot.has_value());
    REQUIRE(lastPersistAt.time_since_epoch().count() == 0);

    persistSucceeds = true;
    SessionRecoveryManager::maybePersistSessionRecoverySnapshot(context, false);
    REQUIRE(buildCalls == 2);
    REQUIRE(persistCalls == 2);
    REQUIRE(persistedSnapshot.has_value());
    REQUIRE(persistedSnapshot->activeSource == "audio/source.wav");
    const auto persistedAt = lastPersistAt;
    REQUIRE(persistedAt.time_since_epoch().count() > 0);

    SessionRecoveryManager::maybePersistSessionRecoverySnapshot(context, false);
    REQUIRE(buildCalls == 2);
    REQUIRE(persistCalls == 2);
    REQUIRE(lastPersistAt == persistedAt);

    SessionRecoveryManager::maybePersistSessionRecoverySnapshot(context, true);
    REQUIRE(buildCalls == 3);
    REQUIRE(persistCalls == 3);
    REQUIRE(lastPersistAt >= persistedAt);
}
