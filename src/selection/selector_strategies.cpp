// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "selection/selector_strategies.h"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <numeric>
#include <thread>

#include "core/constants.h"

namespace david303ttl::wfcTTL::selection::detail {

namespace {

constexpr int kNoBin = -1;
constexpr size_t kMinCandidatesPerWorker = 256U;
constexpr int kMedianIndexDivisor = 2;

[[nodiscard]] std::vector<float> similaritiesTo(const PreparedInputs &prepared, const size_t reference)
{
    std::vector<float> row(prepared.candidates.size(), 0.0f);
    const auto fill = [&prepared, &row, reference](const size_t begin, const size_t end) {
        for (size_t other = begin; other < end; ++other)
        {
            row[other] =
                dsp::cycleSimilarity(prepared.candidates[reference].shape, prepared.candidates[other].shape);
        }
    };

    const auto workers = std::min<size_t>(std::max(1U, std::thread::hardware_concurrency()),
                                          row.size() / kMinCandidatesPerWorker);
    if (workers <= 1U)
    {
        fill(0U, row.size());
        return row;
    }

    const auto chunk = (row.size() + workers - 1U) / workers;
    std::vector<std::future<void>> pending;
    for (size_t begin = chunk; begin < row.size(); begin += chunk)
    {
        pending.push_back(std::async(std::launch::async, fill, begin, std::min(begin + chunk, row.size())));
    }
    fill(0U, chunk);
    for (auto &part : pending)
    {
        part.get();
    }
    return row;
}

[[nodiscard]] std::vector<size_t> rotationOrder(const PreparedInputs &prepared)
{
    std::vector<int> medians(prepared.candidatesByBin.size(), 0);
    for (size_t bin = 0; bin < prepared.candidatesByBin.size(); ++bin)
    {
        const auto &members = prepared.candidatesByBin[bin];
        if (!members.empty())
        {
            medians[bin] = prepared.candidates[members[members.size() / kMedianIndexDivisor]].source.originalIndex;
        }
    }

    std::vector<size_t> order(prepared.candidatesByBin.size());
    std::iota(order.begin(), order.end(), 0U);
    std::stable_sort(order.begin(), order.end(),
                     [&medians](const size_t lhs, const size_t rhs) { return medians[lhs] < medians[rhs]; });
    return order;
}

[[nodiscard]] std::vector<size_t> unpickedIn(const Picks &picks, const std::vector<size_t> &members)
{
    std::vector<size_t> remaining;
    remaining.reserve(members.size());
    std::copy_if(members.begin(), members.end(), std::back_inserter(remaining),
                 [&picks](const size_t candidate) { return !picks.contains(candidate); });
    return remaining;
}

[[nodiscard]] std::vector<size_t> unpicked(const Picks &picks)
{
    std::vector<size_t> all(picks.inputs().candidates.size());
    std::iota(all.begin(), all.end(), 0U);
    return unpickedIn(picks, all);
}

[[nodiscard]] size_t leastSimilar(const Picks &picks, const std::vector<size_t> &members,
                                  std::mt19937 &rng)
{
    auto best = std::numeric_limits<float>::infinity();
    std::vector<size_t> ties;
    for (const auto candidate : members)
    {
        const auto similarity = picks.nearest(candidate);
        if (similarity + core::constants::kEpsilon < best)
        {
            best = similarity;
            ties.assign(1U, candidate);
        }
        else if (std::abs(similarity - best) <= core::constants::kEpsilon)
        {
            ties.push_back(candidate);
        }
    }

    if (ties.size() == 1U)
    {
        return ties.front();
    }
    std::uniform_int_distribution<int> tieIndex(0, static_cast<int>(ties.size()) - 1);
    return ties[static_cast<size_t>(tieIndex(rng))];
}

void redistributeSurplusBins(Picks &picks, const std::vector<int> &targetPerBin, std::mt19937 &rng)
{
    const auto &prepared = picks.inputs();
    while (!picks.cancelled())
    {
        int deficitBin = kNoBin;
        int surplusBin = kNoBin;
        int deficit = 0;
        int surplus = 0;
        for (size_t bin = 0; bin < targetPerBin.size(); ++bin)
        {
            const auto difference = targetPerBin[bin] - picks.perBin()[bin];
            if (difference > deficit && !unpickedIn(picks, prepared.candidatesByBin[bin]).empty())
            {
                deficit = difference;
                deficitBin = static_cast<int>(bin);
            }
            if (-difference > surplus)
            {
                surplus = -difference;
                surplusBin = static_cast<int>(bin);
            }
        }
        if (deficitBin == kNoBin || surplusBin == kNoBin)
        {
            return;
        }

        size_t evicted = 0U;
        auto evictedSimilarity = -std::numeric_limits<float>::infinity();
        for (const auto candidate : picks.candidates())
        {
            if (prepared.candidates[candidate].binIndex == surplusBin && picks.nearest(candidate) > evictedSimilarity)
            {
                evicted = candidate;
                evictedSimilarity = picks.nearest(candidate);
            }
        }
        picks.remove(evicted);

        const auto members = unpickedIn(picks, prepared.candidatesByBin[static_cast<size_t>(deficitBin)]);
        const auto replacement = leastSimilar(picks, members, rng);
        picks.add(replacement);
    }
}

}

Picks::Picks(const PreparedInputs &prepared, std::function<bool()> cancelRequested)
    : prepared_(prepared), nearestPick_(prepared.candidates.size(), 0.0f), isPicked_(prepared.candidates.size(), false),
      perBin_(prepared.candidateCountPerBin.size(), 0), cancelRequested_(std::move(cancelRequested))
{
}

bool Picks::cancelled()
{
    if (!cancelled_ && cancelRequested_)
    {
        cancelled_ = cancelRequested_();
    }
    return cancelled_;
}

void Picks::add(const size_t candidate)
{
    closestPairSimilarity_ = std::max(closestPairSimilarity_, nearestPick_[candidate]);
    auto row = similaritiesTo(prepared_, candidate);
    row[candidate] = 0.0f;
    for (size_t other = 0; other < row.size(); ++other)
    {
        nearestPick_[other] = std::max(nearestPick_[other], row[other]);
    }
    picked_.push_back(candidate);
    similarityRows_.push_back(std::move(row));
    isPicked_[candidate] = true;
    ++perBin_[static_cast<size_t>(prepared_.candidates[candidate].binIndex)];
}

void Picks::remove(const size_t candidate)
{
    const auto position = std::distance(picked_.begin(), std::find(picked_.begin(), picked_.end(), candidate));
    picked_.erase(picked_.begin() + position);
    similarityRows_.erase(similarityRows_.begin() + position);
    isPicked_[candidate] = false;
    --perBin_[static_cast<size_t>(prepared_.candidates[candidate].binIndex)];

    std::fill(nearestPick_.begin(), nearestPick_.end(), 0.0f);
    for (const auto &row : similarityRows_)
    {
        for (size_t other = 0; other < row.size(); ++other)
        {
            nearestPick_[other] = std::max(nearestPick_[other], row[other]);
        }
    }

    closestPairSimilarity_ = 0.0f;
    for (const auto pickedCandidate : picked_)
    {
        closestPairSimilarity_ = std::max(closestPairSimilarity_, nearestPick_[pickedCandidate]);
    }
}

std::vector<size_t> Picks::inSourceOrder() const
{
    auto ordered = picked_;
    std::sort(ordered.begin(), ordered.end(), [this](const size_t lhs, const size_t rhs) {
        return prepared_.candidates[lhs].source.originalIndex < prepared_.candidates[rhs].source.originalIndex;
    });
    return ordered;
}

void selectThresholdUnique(Picks &picks, const Config &config, const int maxSelectable, std::mt19937 &rng)
{
    const auto &prepared = picks.inputs();
    const auto target = static_cast<size_t>(maxSelectable);
    const auto allowsAny = config.similarityLimit >= core::constants::kSelectionRangeMax;
    const auto order = rotationOrder(prepared);

    auto queues = prepared.candidatesByBin;
    for (auto &queue : queues)
    {
        std::shuffle(queue.begin(), queue.end(), rng);
    }

    std::vector<size_t> next(queues.size(), 0U);
    auto progressed = true;
    while (progressed && picks.size() < target && !picks.cancelled())
    {
        progressed = false;
        for (const auto bin : order)
        {
            while (picks.size() < target && next[bin] < queues[bin].size() && !picks.cancelled())
            {
                const auto candidate = queues[bin][next[bin]++];
                if (picks.size() == 0U || allowsAny || picks.nearest(candidate) < config.similarityLimit)
                {
                    picks.add(candidate);
                    progressed = true;
                    break;
                }
            }
        }
    }

}

void selectMaxMin(Picks &picks, const int maxSelectable, std::mt19937 &rng)
{
    const auto &prepared = picks.inputs();
    const auto target = static_cast<size_t>(maxSelectable);
    const auto targetPerBin = distributeLargestRemainder(prepared.candidateCountPerBin, maxSelectable);
    const auto order = rotationOrder(prepared);

    for (const auto bin : order)
    {
        if (picks.size() < target && !prepared.candidatesByBin[bin].empty() && !picks.cancelled())
        {
            picks.add(leastSimilar(picks, prepared.candidatesByBin[bin], rng));
        }
    }

    auto progressed = true;
    while (progressed && picks.size() < target && !picks.cancelled())
    {
        progressed = false;
        for (const auto bin : order)
        {
            if (picks.size() >= target || picks.perBin()[bin] >= targetPerBin[bin] || picks.cancelled())
            {
                continue;
            }
            const auto remaining = unpickedIn(picks, prepared.candidatesByBin[bin]);
            if (!remaining.empty())
            {
                picks.add(leastSimilar(picks, remaining, rng));
                progressed = true;
            }
        }
    }

    redistributeSurplusBins(picks, targetPerBin, rng);

    while (picks.size() < target && !picks.cancelled())
    {
        const auto remaining = unpicked(picks);
        if (remaining.empty())
        {
            break;
        }
        picks.add(leastSimilar(picks, remaining, rng));
    }
}

}
