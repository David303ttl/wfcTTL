// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_LIBRARY_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_LIBRARY_PORT_H

#include <string>
#include <unordered_map>
#include <vector>

#include "ui/workflow_chain_types.h"
#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowLibraryPort
{
  public:
    virtual ~IWorkflowLibraryPort() = default;

    [[nodiscard]] virtual const std::vector<std::string> &selectedCycleIds() const noexcept = 0;
    virtual void setSelectedCycleIds(const std::vector<std::string> &cycleIds) noexcept = 0;
    virtual void addSelectedCycleId(const std::string &cycleId) noexcept = 0;
    virtual void removeSelectedCycleId(const std::string &cycleId) noexcept = 0;
    virtual void toggleSelectedCycleId(const std::string &cycleId) noexcept = 0;
    virtual void clearSelectedCycleIds() noexcept = 0;

    [[nodiscard]] virtual const std::vector<std::string> &chainCycleIds() const noexcept = 0;
    [[nodiscard]] virtual bool chainDirty() const noexcept = 0;
    [[nodiscard]] virtual bool addCycleToChain(const std::string &chainRef) = 0;
    [[nodiscard]] virtual bool deleteChainIndices(const std::vector<size_t> &indices) = 0;
    [[nodiscard]] virtual bool moveChainIndex(size_t fromIndex, size_t toIndex) = 0;
    [[nodiscard]] virtual bool swapChainIndices(size_t a, size_t b) = 0;
    [[nodiscard]] virtual bool sortChain(ChainSortMode mode,
                                         const std::unordered_map<std::string, ChainCycleSortFeatures> &cycleFeatures = {}) = 0;
    [[nodiscard]] virtual bool undo() = 0;
    [[nodiscard]] virtual bool redo() = 0;
    virtual void discardDirtyEdits() = 0;

    [[nodiscard]] virtual FrameViewViewportState libraryViewport() const noexcept = 0;
    virtual void setLibraryViewport(const FrameViewViewportState &viewport) noexcept = 0;
};

}

#endif
