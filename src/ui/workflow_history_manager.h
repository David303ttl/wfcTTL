// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_HISTORY_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_HISTORY_MANAGER_H

#include <string>
#include <unordered_map>
#include <vector>

#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui {

struct WorkflowHistoryState
{
    std::vector<std::string> chainCycleIds;
    std::vector<std::string> selectedCycleIds;
    RuntimeSettingsSnapshot runtimeSettings{};
    bool chainDirty{false};
    int focusedCycleId{0};
    TierState tierState{};
    std::vector<std::string> availableCycleIds;
    CycleSpanMap detectedCycleSpans;
    CycleSpanMap correctedCycleSpans;
    CycleCurationMap cycleCurations;
};

class WorkflowHistoryManager
{
  public:
    void clear() noexcept;
    void push(const WorkflowHistoryState& state);
    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;
    [[nodiscard]] bool undo(const WorkflowHistoryState& currentState,
                            WorkflowHistoryState& restoredState);
    [[nodiscard]] bool redo(const WorkflowHistoryState& currentState,
                            WorkflowHistoryState& restoredState);

  private:
    void trimUndoHistory();

    std::vector<WorkflowHistoryState> undoStack_{};
    std::vector<WorkflowHistoryState> redoStack_{};
};

}

#endif
