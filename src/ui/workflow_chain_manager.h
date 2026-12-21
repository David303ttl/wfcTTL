// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_CHAIN_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_CHAIN_MANAGER_H

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "ui/workflow_chain_types.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowChainManager
{
  public:
    [[nodiscard]] const std::vector<std::string>& chainCycleIds() const noexcept;
    void clear() noexcept;
    void setChainCycleIds(const std::vector<std::string>& chainCycleIds);
    void setChainFromCycleIds(const std::vector<int>& cycleIds, std::optional<int> maxCount = std::nullopt);
    [[nodiscard]] bool addCycleToChain(const std::string& chainRef);
    [[nodiscard]] bool canDeleteChainIndex(size_t index) const noexcept;
    [[nodiscard]] bool deleteChainIndex(size_t index);
    [[nodiscard]] bool canMoveChainIndex(size_t fromIndex, size_t toIndex) const noexcept;
    [[nodiscard]] bool moveChainIndex(size_t fromIndex, size_t toIndex);
    [[nodiscard]] bool canSwapChainIndices(size_t a, size_t b) const noexcept;
    [[nodiscard]] bool swapChainIndices(size_t a, size_t b);
    [[nodiscard]] bool sortChain(ChainSortMode mode,
                                 const std::unordered_map<std::string, ChainCycleSortFeatures>& cycleFeatures = {});

    [[nodiscard]] static std::string makeCycleLabel(int cycleId);
    [[nodiscard]] static std::optional<int> parseCycleIdFromLabel(const std::string& label);
    [[nodiscard]] static bool isLibraryChainRef(const std::string& chainRef);
    [[nodiscard]] static std::optional<int> chainRefCycleId(const std::string& chainRef);

  private:
    std::vector<std::string> chainCycleIds_{};
};

}

#endif
