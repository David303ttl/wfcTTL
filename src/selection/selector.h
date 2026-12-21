// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_SELECTION_SELECTOR_H
#define DAVID303TTL_WFCTTL_SELECTION_SELECTOR_H

#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/constants.h"
#include "core/result.h"
#include "dsp/cycle_similarity.h"

namespace david303ttl::wfcTTL::selection {

class UniqueShapes
{
  public:
    explicit UniqueShapes(float limit) : limit_(limit) {}
    [[nodiscard]] bool accept(std::span<const float> samples, const std::function<bool()> &cancelled);

  private:
    float limit_;
    std::vector<dsp::CycleShape> retained_;
};

enum class Strategy
{
    ThresholdUnique,
    MaxMin
};

enum class BalanceAxis
{
    SpectralCentroid,
    F0,
    OddEven,
    Hybrid
};

struct Candidate
{
    int originalIndex{0};
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float oddEvenRatio{0.0f};
    float confidence{0.0f};
    std::span<const float> samples{};
};

struct PrefilterRules
{
    bool operator==(const PrefilterRules &) const = default;

    std::optional<float> minConfidence;
    std::optional<std::pair<float, float>> centroidRangeHz;
    std::optional<std::pair<float, float>> f0RangeHz;
};

struct Config
{
    Strategy strategy{Strategy::ThresholdUnique};
    int targetCount{core::constants::kDefaultTargetCount};
    int numBins{core::constants::kDefaultNumBins};
    float similarityLimit{core::constants::kDefaultSimilarityLimit};
    BalanceAxis balanceBy{BalanceAxis::SpectralCentroid};
    int seed{core::constants::kDefaultSelectionSeed};
    PrefilterRules prefilterRules;
    int chainMultiplier{core::constants::kDefaultChainMultiplier};
    bool unbounded{false};
};

struct Result
{
    std::vector<int> selectedIndices;
    bool underfilledExportBlocked{false};
    float closestPairSimilarity{0.0f};
};

[[nodiscard]] bool isValidFrequencyRange(const std::optional<std::pair<float, float>> &range) noexcept;
[[nodiscard]] core::Result<void> validateConfig(const Config &config) noexcept;

class Selector
{
  public:
    core::Result<Result> run(std::span<const Candidate> candidates, const Config &config,
                             const std::function<bool()> &cancelRequested = {}) const;
};

}

#endif
