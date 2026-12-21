// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_PERSISTENCE_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_PERSISTENCE_PORT_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_import_types.h"
#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowPersistencePort
{
  public:
    virtual ~IWorkflowPersistencePort() = default;

    virtual void saveCurrentFileState(double sampleRate,
                                      std::optional<bool> usesPresetDuration = std::nullopt,
                                      std::optional<int> presetDurationSeconds = std::nullopt) = 0;
    virtual void restoreCurrentFileState(double sampleRate, int sourceLengthSamples) = 0;

    [[nodiscard]] virtual const std::vector<PerFileWorkflowState> &perFileWorkflowStates() const noexcept = 0;
    [[nodiscard]] virtual std::optional<WorkingRegionSnapshot> currentFileWorkingRegionSnapshot() const noexcept = 0;
    virtual void restorePerFileWorkflowStates(const std::vector<PerFileWorkflowState> &states) = 0;
    virtual void restorePerFileWorkflowStateForSessionRecovery(const std::filesystem::path &sourcePath,
                                                               const WorkingRegionSnapshot &region) = 0;

    [[nodiscard]] virtual const std::optional<CrashNotice> &crashNotice() const noexcept = 0;
    virtual void showCrashNotice(std::string crashId,
                                 std::string timestamp,
                                 std::string causeSummary,
                                 std::filesystem::path diagnosticsPath) = 0;
    virtual void dismissCrashNotice(const std::string &crashId) = 0;
    [[nodiscard]] virtual const std::vector<std::string> &recoverableDiagnostics() const noexcept = 0;
};

}

#endif
