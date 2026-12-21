// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_APP_SESSION_MANAGER_H
#define DAVID303TTL_WFCTTL_APP_SESSION_MANAGER_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/result.h"
#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::app {

struct RecoverySnapshot
{
    std::filesystem::path activeSource;
    ui::WorkingRegionSnapshot workingRegion{};
    std::vector<std::string> chainRefs;
    int targetFrameCount{0};
    int frameLength{0};
    std::string currentTab;
    std::string timestampUtc;
};

class SessionManager
{
  public:
    void reset() noexcept;
    [[nodiscard]] core::Result<std::string> ensureLibraryGroupId(const std::filesystem::path &libraryRoot);
    [[nodiscard]] bool beginRecoveryTracking(const std::filesystem::path &root);
    [[nodiscard]] bool persistRecoverySnapshot(const RecoverySnapshot &snapshot);
    void markCleanShutdown();
    [[nodiscard]] bool hasUncleanShutdown() const noexcept;
    [[nodiscard]] const std::optional<RecoverySnapshot> &latestRecoverySnapshot() const noexcept;
    [[nodiscard]] const std::string &recoveryDiagnostic() const noexcept;
    [[nodiscard]] std::filesystem::path recoveryStatePath() const noexcept;

  private:
    bool writeRecoveryState(const std::optional<RecoverySnapshot> &snapshot, bool cleanShutdown) const;
    [[nodiscard]] bool loadRecoveryState();

    std::string libraryGroupId_;
    std::filesystem::path recoveryStatePath_;
    std::optional<RecoverySnapshot> latestRecoverySnapshot_{};
    std::string recoveryDiagnostic_;
    bool uncleanShutdownDetected_{false};
};

}

#endif
