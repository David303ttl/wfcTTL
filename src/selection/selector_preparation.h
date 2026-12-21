// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_SELECTION_SELECTOR_PREPARATION_H
#define DAVID303TTL_WFCTTL_SELECTION_SELECTOR_PREPARATION_H

#include <functional>
#include <span>
#include <vector>

#include "core/result.h"
#include "dsp/cycle_similarity.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::selection::detail {

struct PreparedCandidate
{
    Candidate source;
    int binIndex{0};
    dsp::CycleShape shape;
};

struct PreparedInputs
{
    std::vector<PreparedCandidate> candidates;
    std::vector<int> candidateCountPerBin;
    std::vector<std::vector<size_t>> candidatesByBin;
};

[[nodiscard]] core::Result<PreparedInputs> prepareInputs(std::span<const Candidate> input, const Config& config,
                                                         const std::function<bool()> &cancelRequested = {});

[[nodiscard]] bool isFiniteCandidate(const Candidate& candidate) noexcept;

[[nodiscard]] float axisValue(const Candidate& candidate, const BalanceAxis axis) noexcept;

[[nodiscard]] bool passesPrefilter(const Candidate& candidate, const PrefilterRules& rules) noexcept;

[[nodiscard]] core::Result<std::vector<int>>
createQuantileBins(const std::vector<float>& values, const int numBins,
                   const std::function<bool()> &cancelRequested = {});

[[nodiscard]] std::vector<int> distributeLargestRemainder(const std::vector<int>& candidateCountPerBin,
                                                          const int totalSlots);

}

#endif
