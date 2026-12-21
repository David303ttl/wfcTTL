// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_chain_types.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr int kNaturalSortEqual = 0;
constexpr int kNaturalSortLess = -1;
constexpr int kNaturalSortGreater = 1;
constexpr uint64_t kDecimalBase = 10;

[[nodiscard]] constexpr bool isDigit(const char c) noexcept
{
    return c >= '0' && c <= '9';
}

[[nodiscard]] std::pair<uint64_t, size_t> parseNumber(std::string_view str, size_t pos) noexcept
{
    uint64_t value = 0;
    while (pos < str.size() && isDigit(str[pos]))
    {
        value = value * kDecimalBase + static_cast<uint64_t>(str[pos] - '0');
        ++pos;
    }
    return {value, pos};
}

[[nodiscard]] bool isAttributeSortMode(const ChainSortMode mode) noexcept
{
    return mode == ChainSortMode::CentroidAscending || mode == ChainSortMode::CentroidDescending ||
            mode == ChainSortMode::F0Ascending || mode == ChainSortMode::F0Descending ||
            mode == ChainSortMode::RmsAscending || mode == ChainSortMode::RmsDescending;
}

[[nodiscard]] bool isAscendingSortMode(const ChainSortMode mode) noexcept
{
    return mode == ChainSortMode::CycleIdAscending || mode == ChainSortMode::CentroidAscending ||
            mode == ChainSortMode::F0Ascending || mode == ChainSortMode::RmsAscending ||
            mode == ChainSortMode::SourceAscending;
}

[[nodiscard]] std::optional<float> featureValueForSortMode(const ChainSortMode mode,
                                                            const ChainCycleSortFeatures& features) noexcept
{
    switch (mode)
    {
    case ChainSortMode::CentroidAscending:
    case ChainSortMode::CentroidDescending:
        return features.spectralCentroidHz;
    case ChainSortMode::F0Ascending:
    case ChainSortMode::F0Descending:
        return features.f0Hz;
    case ChainSortMode::RmsAscending:
    case ChainSortMode::RmsDescending:
        return features.rms;
    case ChainSortMode::CycleIdAscending:
    case ChainSortMode::CycleIdDescending:
    case ChainSortMode::SourceAscending:
    case ChainSortMode::SourceDescending:
        break;
    }

    return std::nullopt;
}

}

std::vector<size_t>
makeSortedCycleOrder(const std::vector<int>& cycleIds, const ChainSortMode mode,
                     const std::vector<std::optional<ChainCycleSortFeatures>>& cycleFeatures)
{
    std::vector<size_t> order(cycleIds.size());
    for (size_t index = 0; index < order.size(); ++index)
    {
        order[index] = index;
    }

    const auto ascending = isAscendingSortMode(mode);
    std::stable_sort(order.begin(), order.end(),
                     [&cycleIds, mode, ascending, &cycleFeatures](const size_t lhsIndex, const size_t rhsIndex) {
                         const auto leftId = cycleIds[lhsIndex];
                         const auto rightId = cycleIds[rhsIndex];
                         const auto leftValid = leftId > core::constants::kNoCycleId;
                         const auto rightValid = rightId > core::constants::kNoCycleId;
                         if (leftValid != rightValid)
                         {
                             return leftValid;
                         }
                         if (!leftValid)
                         {
                             return false;
                         }

                         if (!isAttributeSortMode(mode))
                         {
                             if (leftId != rightId)
                             {
                                 return ascending ? leftId < rightId : leftId > rightId;
                             }
                             return false;
                         }

                         const auto featuresAt = [&cycleFeatures](const size_t index) {
                             return index < cycleFeatures.size() ? cycleFeatures[index] : std::nullopt;
                         };
                         const auto leftFeatures = featuresAt(lhsIndex);
                         const auto rightFeatures = featuresAt(rhsIndex);
                         const auto leftValue = leftFeatures.has_value()
                                                    ? featureValueForSortMode(mode, *leftFeatures)
                                                    : std::nullopt;
                         const auto rightValue = rightFeatures.has_value()
                                                     ? featureValueForSortMode(mode, *rightFeatures)
                                                     : std::nullopt;

                         if (leftValue.has_value() && rightValue.has_value() && *leftValue != *rightValue)
                         {
                             return ascending ? *leftValue < *rightValue : *leftValue > *rightValue;
                         }
                         if (leftValue.has_value() != rightValue.has_value())
                         {
                             return leftValue.has_value();
                         }
                         if (leftId != rightId)
                         {
                             return leftId < rightId;
                         }
                         return false;
                     });
    return order;
}

int compareNaturalSort(const std::string_view lhs, const std::string_view rhs) noexcept
{
    size_t leftPos = 0;
    size_t rightPos = 0;

    while (leftPos < lhs.size() && rightPos < rhs.size())
    {
        const char leftChar = lhs[leftPos];
        const char rightChar = rhs[rightPos];

        if (isDigit(leftChar) && isDigit(rightChar))
        {
            const auto [leftNum, leftNext] = parseNumber(lhs, leftPos);
            const auto [rightNum, rightNext] = parseNumber(rhs, rightPos);

            if (leftNum != rightNum)
            {
                return leftNum < rightNum ? kNaturalSortLess : kNaturalSortGreater;
            }

            leftPos = leftNext;
            rightPos = rightNext;
        }
        else
        {
            if (leftChar != rightChar)
            {
                return static_cast<unsigned char>(leftChar) < static_cast<unsigned char>(rightChar)
                           ? kNaturalSortLess
                           : kNaturalSortGreater;
            }

            ++leftPos;
            ++rightPos;
        }
    }

    if (leftPos < lhs.size())
    {
        return kNaturalSortGreater;
    }
    if (rightPos < rhs.size())
    {
        return kNaturalSortLess;
    }

    return kNaturalSortEqual;
}

}
