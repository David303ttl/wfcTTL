// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_chain_manager.h"

#include <algorithm>
#include <sstream>
#include <string_view>

#include "core/constants.h"
#include "core/numeric_utils.h"
#include "pipeline/library/cycle_table.h"

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr char kCycleLabelPrefix[] = "Cycle ";

[[nodiscard]] bool parseChainCycleIds(const std::vector<std::string>& labels, std::vector<int>& cycleIds)
{
    cycleIds.clear();
    if (labels.empty())
    {
        return false;
    }

    cycleIds.reserve(labels.size());
    for (const auto& label : labels)
    {
        const auto cycleId = WorkflowChainManager::chainRefCycleId(label);
        if (!cycleId.has_value())
        {
            cycleIds.clear();
            return false;
        }
        cycleIds.push_back(*cycleId);
    }

    return true;
}

}

const std::vector<std::string>& WorkflowChainManager::chainCycleIds() const noexcept
{
    return chainCycleIds_;
}

void WorkflowChainManager::clear() noexcept
{
    chainCycleIds_.clear();
}

void WorkflowChainManager::setChainCycleIds(const std::vector<std::string>& chainCycleIds)
{
    chainCycleIds_ = chainCycleIds;
}

void WorkflowChainManager::setChainFromCycleIds(const std::vector<int>& cycleIds, const std::optional<int> maxCount)
{
    chainCycleIds_.clear();
    const auto limit = maxCount.has_value() ? std::max(0, *maxCount) : static_cast<int>(cycleIds.size());
    chainCycleIds_.reserve(static_cast<size_t>(limit));

    int emitted = 0;
    for (const auto cycleId : cycleIds)
    {
        if (emitted >= limit)
        {
            break;
        }
        if (cycleId <= core::constants::kNoCycleId)
        {
            continue;
        }
        chainCycleIds_.push_back(makeCycleLabel(cycleId));
        ++emitted;
    }
}

bool WorkflowChainManager::addCycleToChain(const std::string& chainRef)
{
    if (!chainRefCycleId(chainRef).has_value())
    {
        return false;
    }

    chainCycleIds_.push_back(chainRef);
    return true;
}

bool WorkflowChainManager::canDeleteChainIndex(const size_t index) const noexcept
{
    return index < chainCycleIds_.size();
}

bool WorkflowChainManager::deleteChainIndex(const size_t index)
{
    if (!canDeleteChainIndex(index))
    {
        return false;
    }

    chainCycleIds_.erase(chainCycleIds_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool WorkflowChainManager::canMoveChainIndex(const size_t fromIndex, const size_t toIndex) const noexcept
{
    return fromIndex < chainCycleIds_.size() && toIndex < chainCycleIds_.size() && fromIndex != toIndex;
}

bool WorkflowChainManager::moveChainIndex(const size_t fromIndex, const size_t toIndex)
{
    if (!canMoveChainIndex(fromIndex, toIndex))
    {
        return false;
    }

    const auto value = chainCycleIds_[fromIndex];
    chainCycleIds_.erase(chainCycleIds_.begin() + static_cast<std::ptrdiff_t>(fromIndex));
    chainCycleIds_.insert(chainCycleIds_.begin() + static_cast<std::ptrdiff_t>(toIndex), value);
    return true;
}

bool WorkflowChainManager::canSwapChainIndices(const size_t a, const size_t b) const noexcept
{
    return a < chainCycleIds_.size() && b < chainCycleIds_.size() && a != b;
}

bool WorkflowChainManager::swapChainIndices(const size_t a, const size_t b)
{
    if (!canSwapChainIndices(a, b))
    {
        return false;
    }

    std::swap(chainCycleIds_[a], chainCycleIds_[b]);
    return true;
}

bool WorkflowChainManager::sortChain(const ChainSortMode mode,
                                     const std::unordered_map<std::string, ChainCycleSortFeatures>& cycleFeatures)
{
    if (mode == ChainSortMode::SourceAscending || mode == ChainSortMode::SourceDescending)
    {
        return false;
    }

    std::vector<int> cycleIds;
    if (!parseChainCycleIds(chainCycleIds_, cycleIds))
    {
        return false;
    }

    std::vector<std::optional<ChainCycleSortFeatures>> featuresByIndex;
    featuresByIndex.reserve(chainCycleIds_.size());
    for (const auto& chainRef : chainCycleIds_)
    {
        const auto found = cycleFeatures.find(chainRef);
        featuresByIndex.push_back(found != cycleFeatures.end() ? std::optional(found->second) : std::nullopt);
    }

    const auto order = makeSortedCycleOrder(cycleIds, mode, featuresByIndex);
    std::vector<std::string> sortedChain;
    sortedChain.reserve(chainCycleIds_.size());
    for (const auto index : order)
    {
        sortedChain.push_back(chainCycleIds_[index]);
    }
    chainCycleIds_ = std::move(sortedChain);
    return true;
}

std::string WorkflowChainManager::makeCycleLabel(const int cycleId)
{
    std::ostringstream stream;
    stream << kCycleLabelPrefix << cycleId;
    return stream.str();
}

std::optional<int> WorkflowChainManager::parseCycleIdFromLabel(const std::string& label)
{
    if (!label.starts_with(kCycleLabelPrefix))
    {
        return std::nullopt;
    }

    const auto value = std::string_view(label).substr(std::char_traits<char>::length(kCycleLabelPrefix));
    if (value.empty())
    {
        return std::nullopt;
    }

    return core::parseInteger<int>(value, core::constants::kNoCycleId + 1);
}

bool WorkflowChainManager::isLibraryChainRef(const std::string& chainRef)
{
    return pipeline::library::parseCycleKey(chainRef).has_value();
}

std::optional<int> WorkflowChainManager::chainRefCycleId(const std::string& chainRef)
{
    if (const auto key = pipeline::library::parseCycleKey(chainRef); key.has_value())
    {
        return key->cycleId;
    }
    return parseCycleIdFromLabel(chainRef);
}

}
