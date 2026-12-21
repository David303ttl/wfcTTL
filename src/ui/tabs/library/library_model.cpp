// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/library/library_model.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "core/string_utils.h"

namespace david303ttl::wfcTTL::ui::tabs {

ChainSortMode LibraryModel::selectedLibrarySortMode() const noexcept
{
    return selectedLibrarySortMode_;
}

ChainSortMode LibraryModel::selectedChainSortMode() const noexcept
{
    return selectedChainSortMode_;
}

const std::string &LibraryModel::searchQuery() const noexcept
{
    return filters_.query;
}

void LibraryModel::setSelectedLibrarySortMode(const ChainSortMode mode) noexcept
{
    selectedLibrarySortMode_ = mode;
}

void LibraryModel::setSelectedChainSortMode(const ChainSortMode mode) noexcept
{
    selectedChainSortMode_ = mode;
}

LibraryModel::Range LibraryModel::parseRange(const std::string &text)
{
    Range range;
    if (text.empty()) return range;
    const auto colon = text.find(':');
    if (colon == std::string::npos || text.find(':', colon + 1) != std::string::npos)
    {
        range.valid = false;
        return range;
    }
    const auto parseBound = [](const std::string_view value, std::optional<double> &bound) {
        if (value.empty()) return true;
        double number = 0;
        const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || !std::isfinite(number)) return false;
        bound = number;
        return true;
    };
    range.valid = parseBound(std::string_view(text).substr(0, colon), range.min) &&
                  parseBound(std::string_view(text).substr(colon + 1), range.max) &&
                  (!range.min || !range.max || *range.min <= *range.max);
    return range;
}

void LibraryModel::setFilters(const pipeline::LibraryFilterPreset &filters)
{
    filters_ = filters;
    tagLower_ = core::toLowerAscii(filters.tag);
    f0Range_ = parseRange(filters.f0Range);
    centroidRange_ = parseRange(filters.centroidRange);
    rmsRange_ = parseRange(filters.rmsRange);
}

bool LibraryModel::matchesFilters(const pipeline::LibraryIndexEntry &entry) const
{
    const auto matchesRange = [](const Range &range, const float value) {
        return range.valid && (!range.min || value >= *range.min) && (!range.max || value <= *range.max);
    };
    if (!matchesRange(f0Range_, entry.f0Hz) || !matchesRange(centroidRange_, entry.spectralCentroidHz) ||
        !matchesRange(rmsRange_, entry.rms)) return false;
    return tagLower_.empty() || std::any_of(entry.tags.begin(), entry.tags.end(), [this](const auto &candidate) {
        return core::toLowerAscii(candidate) == tagLower_;
    });
}

}
