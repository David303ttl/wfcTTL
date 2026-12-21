// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_MODEL_H
#define DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_MODEL_H

#include <string>
#include <optional>

#include "pipeline/settings.h"
#include "pipeline/library_index.h"
#include "ui/workflow_chain_types.h"

namespace david303ttl::wfcTTL::ui::tabs {

class LibraryModel
{
public:
    LibraryModel() = default;

    [[nodiscard]] ChainSortMode selectedLibrarySortMode() const noexcept;
    [[nodiscard]] ChainSortMode selectedChainSortMode() const noexcept;
    [[nodiscard]] const std::string &searchQuery() const noexcept;

    void setSelectedLibrarySortMode(ChainSortMode mode) noexcept;
    void setSelectedChainSortMode(ChainSortMode mode) noexcept;
    void setFilters(const pipeline::LibraryFilterPreset &filters);
    [[nodiscard]] const pipeline::LibraryFilterPreset &filters() const noexcept { return filters_; }
    [[nodiscard]] bool matchesFilters(const pipeline::LibraryIndexEntry &entry) const;

private:
    struct Range { std::optional<double> min; std::optional<double> max; bool valid{true}; };
    static Range parseRange(const std::string &text);
    ChainSortMode selectedLibrarySortMode_{ChainSortMode::CycleIdDescending};
    ChainSortMode selectedChainSortMode_{ChainSortMode::CycleIdDescending};
    pipeline::LibraryFilterPreset filters_;
    std::string tagLower_;
    Range f0Range_;
    Range centroidRange_;
    Range rmsRange_;
};

}

#endif
