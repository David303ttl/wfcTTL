// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_CHAIN_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_CHAIN_TYPES_H

#include <optional>
#include <string_view>
#include <vector>

namespace david303ttl::wfcTTL::ui {

enum class ChainSortMode
{
    CycleIdAscending,
    CycleIdDescending,
    CentroidAscending,
    CentroidDescending,
    F0Ascending,
    F0Descending,
    RmsAscending,
    RmsDescending,
    SourceAscending,
    SourceDescending
};

struct ChainCycleSortFeatures
{
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float rms{0.0f};
};

[[nodiscard]] std::vector<size_t>
makeSortedCycleOrder(const std::vector<int>& cycleIds, ChainSortMode mode,
                     const std::vector<std::optional<ChainCycleSortFeatures>>& cycleFeatures = {});

[[nodiscard]] int compareNaturalSort(std::string_view lhs, std::string_view rhs) noexcept;

}

#endif
