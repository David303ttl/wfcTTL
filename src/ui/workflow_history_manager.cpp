// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_history_manager.h"

#include <cstddef>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

void WorkflowHistoryManager::clear() noexcept
{
    undoStack_.clear();
    redoStack_.clear();
}

void WorkflowHistoryManager::push(const WorkflowHistoryState& state)
{
    undoStack_.push_back(state);
    trimUndoHistory();
    redoStack_.clear();
}

bool WorkflowHistoryManager::canUndo() const noexcept
{
    return !undoStack_.empty();
}

bool WorkflowHistoryManager::canRedo() const noexcept
{
    return !redoStack_.empty();
}

bool WorkflowHistoryManager::undo(const WorkflowHistoryState& currentState,
                                  WorkflowHistoryState& restoredState)
{
    if (undoStack_.empty())
    {
        return false;
    }

    redoStack_.push_back(currentState);
    restoredState = undoStack_.back();
    undoStack_.pop_back();
    return true;
}

bool WorkflowHistoryManager::redo(const WorkflowHistoryState& currentState,
                                  WorkflowHistoryState& restoredState)
{
    if (redoStack_.empty())
    {
        return false;
    }

    undoStack_.push_back(currentState);
    restoredState = redoStack_.back();
    redoStack_.pop_back();
    return true;
}

void WorkflowHistoryManager::trimUndoHistory()
{
    if (undoStack_.size() > static_cast<size_t>(core::constants::kUiUndoHistoryDepth))
    {
        undoStack_.erase(undoStack_.begin(),
                         undoStack_.begin() + static_cast<std::ptrdiff_t>(
                                                  undoStack_.size() - core::constants::kUiUndoHistoryDepth));
    }
}

}
