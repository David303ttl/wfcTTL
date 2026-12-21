// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "selection/selector_preparation.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

#include "core/constants.h"
#include "core/error.h"

namespace david303ttl::wfcTTL::selection::detail {

constexpr int kNoBinsOrSlots = 0;
constexpr int kEdgeCountOffset = 1;
constexpr int kFirstNonZeroEdgeIndex = 1;
constexpr int kLastBinOffset = 1;

[[nodiscard]] bool cancellationRequested(const std::function<bool()> &cancelRequested)
{
    return cancelRequested && cancelRequested();
}

bool isFiniteCandidate(const Candidate& candidate) noexcept
{
    return std::isfinite(candidate.spectralCentroidHz) && std::isfinite(candidate.f0Hz) &&
           std::isfinite(candidate.oddEvenRatio) && std::isfinite(candidate.confidence);
}

float axisValue(const Candidate& candidate, const BalanceAxis axis) noexcept
{
    switch (axis)
    {
    case BalanceAxis::SpectralCentroid:
        return candidate.spectralCentroidHz;
    case BalanceAxis::F0:
        return candidate.f0Hz;
    case BalanceAxis::OddEven:
        return candidate.oddEvenRatio;
    case BalanceAxis::Hybrid:
        return candidate.spectralCentroidHz;
    }

    return candidate.spectralCentroidHz;
}

bool passesPrefilter(const Candidate& candidate, const PrefilterRules& rules) noexcept
{
    if (!isFiniteCandidate(candidate))
    {
        return false;
    }

    if (rules.minConfidence.has_value() && candidate.confidence + core::constants::kEpsilon < *rules.minConfidence)
    {
        return false;
    }

    if (rules.centroidRangeHz.has_value())
    {
        const auto [minValue, maxValue] = *rules.centroidRangeHz;
        if (candidate.spectralCentroidHz < minValue || candidate.spectralCentroidHz > maxValue)
        {
            return false;
        }
    }

    if (rules.f0RangeHz.has_value())
    {
        const auto [minValue, maxValue] = *rules.f0RangeHz;
        if (candidate.f0Hz < minValue || candidate.f0Hz > maxValue)
        {
            return false;
        }
    }

    return true;
}

core::Result<std::vector<int>>
createQuantileBins(const std::vector<float>& values, const int numBins,
                   const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    if (values.empty() || numBins <= kNoBinsOrSlots)
    {
        return std::vector<int>{};
    }

    const auto effectiveBins = std::min<int>(numBins, static_cast<int>(values.size()));
    std::vector<size_t> order(values.size());
    std::iota(order.begin(), order.end(), 0U);
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    std::stable_sort(order.begin(), order.end(), [&values](const size_t lhs, const size_t rhs) {
        if (values[lhs] == values[rhs])
        {
            return lhs < rhs;
        }
        return values[lhs] < values[rhs];
    });
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    const auto minValue = values[order.front()];
    const auto maxValue = values[order.back()];
    std::vector<float> edges(static_cast<size_t>(effectiveBins + kEdgeCountOffset), 0.0f);
    std::vector<int> assignments(values.size(), 0);
    if (std::abs(maxValue - minValue) <= core::constants::kEpsilon)
    {
        return assignments;
    }

    for (int edgeIndex = 0; edgeIndex <= effectiveBins; ++edgeIndex)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto quantile = static_cast<float>(edgeIndex) / static_cast<float>(effectiveBins);
        edges[static_cast<size_t>(edgeIndex)] = values[order[static_cast<size_t>(
            std::floor(quantile * static_cast<float>(values.size() - 1U)))]];
    }

    for (size_t edgeIndex = static_cast<size_t>(kFirstNonZeroEdgeIndex); edgeIndex < edges.size(); ++edgeIndex)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        edges[edgeIndex] =
            std::max(edges[edgeIndex], edges[edgeIndex - 1U] + core::constants::kEpsilon);
    }

    for (size_t valueIndex = 0; valueIndex < values.size(); ++valueIndex)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        auto assignment = effectiveBins - kLastBinOffset;
        for (int edgeIndex = 0; edgeIndex < effectiveBins; ++edgeIndex)
        {
            if (values[valueIndex] < edges[static_cast<size_t>(edgeIndex + kEdgeCountOffset)])
            {
                assignment = edgeIndex;
                break;
            }
        }
        assignments[valueIndex] = assignment;
    }

    return assignments;
}

std::vector<int> distributeLargestRemainder(const std::vector<int>& candidateCountPerBin,
                                            const int totalSlots)
{
    std::vector<int> result(candidateCountPerBin.size(), 0);
    const auto totalCandidates =
        std::accumulate(candidateCountPerBin.begin(), candidateCountPerBin.end(), 0);
    if (totalCandidates <= kNoBinsOrSlots || totalSlots <= kNoBinsOrSlots)
    {
        return result;
    }

    struct Remainder
    {
        int binIndex{0};
        float value{0.0f};
        int candidateCount{0};
    };

    std::vector<Remainder> remainders;
    remainders.reserve(candidateCountPerBin.size());
    auto assigned = 0;
    for (size_t binIndex = 0; binIndex < candidateCountPerBin.size(); ++binIndex)
    {
        const auto exact = static_cast<float>(totalSlots) * static_cast<float>(candidateCountPerBin[binIndex]) /
                           static_cast<float>(totalCandidates);
        result[binIndex] = std::min(candidateCountPerBin[binIndex], static_cast<int>(std::floor(exact)));
        assigned += result[binIndex];
        remainders.push_back({static_cast<int>(binIndex), exact - static_cast<float>(result[binIndex]),
                              candidateCountPerBin[binIndex]});
    }

    std::stable_sort(remainders.begin(), remainders.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.value != rhs.value)
        {
            return lhs.value > rhs.value;
        }
        if (lhs.candidateCount != rhs.candidateCount)
        {
            return lhs.candidateCount > rhs.candidateCount;
        }
        return lhs.binIndex < rhs.binIndex;
    });

    auto remaining = totalSlots - assigned;
    for (const auto& remainder : remainders)
    {
        if (remaining <= kNoBinsOrSlots)
        {
            break;
        }
        if (result[static_cast<size_t>(remainder.binIndex)] >= remainder.candidateCount)
        {
            continue;
        }
        ++result[static_cast<size_t>(remainder.binIndex)];
        --remaining;
    }

    return result;
}

core::Result<PreparedInputs> prepareInputs(std::span<const Candidate> input, const Config& config,
                                           const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    PreparedInputs prepared;
    std::vector<Candidate> filtered;
    filtered.reserve(input.size());
    for (const auto& candidate : input)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        if (passesPrefilter(candidate, config.prefilterRules))
        {
            filtered.push_back(candidate);
        }
    }
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    std::stable_sort(filtered.begin(), filtered.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.originalIndex < rhs.originalIndex;
    });
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    std::vector<float> axisValues;
    axisValues.reserve(filtered.size());
    for (const auto& candidate : filtered)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        axisValues.push_back(axisValue(candidate, config.balanceBy));
    }

    const auto effectiveBins = std::min<int>(
        std::max(core::constants::kSelectionMinBins, config.numBins), static_cast<int>(filtered.size()));
    auto quantileBins = createQuantileBins(axisValues, effectiveBins, cancelRequested);
    if (!quantileBins)
    {
        return quantileBins.error();
    }
    auto assignments = std::move(quantileBins.value());

    prepared.candidates.reserve(filtered.size());
    prepared.candidateCountPerBin.assign(static_cast<size_t>(effectiveBins), 0);
    prepared.candidatesByBin.assign(static_cast<size_t>(effectiveBins), {});
    for (size_t index = 0; index < filtered.size(); ++index)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        PreparedCandidate preparedCandidate;
        preparedCandidate.source = filtered[index];
        preparedCandidate.binIndex =
            assignments.empty() ? core::constants::kSelectionDefaultBinIndex : assignments[index];
        preparedCandidate.shape = dsp::makeCycleShape(filtered[index].samples);
        prepared.candidateCountPerBin[static_cast<size_t>(preparedCandidate.binIndex)]++;
        prepared.candidatesByBin[static_cast<size_t>(preparedCandidate.binIndex)].push_back(index);
        prepared.candidates.push_back(std::move(preparedCandidate));
    }

    for (auto& bin : prepared.candidatesByBin)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        std::stable_sort(bin.begin(), bin.end(), [&prepared](const size_t lhs, const size_t rhs) {
            return prepared.candidates[lhs].source.originalIndex < prepared.candidates[rhs].source.originalIndex;
        });
    }

    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    return prepared;
}

}
