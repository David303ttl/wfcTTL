// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_SELECTION_SELECTOR_STRATEGIES_H
#define DAVID303TTL_WFCTTL_SELECTION_SELECTOR_STRATEGIES_H

#include <cstddef>
#include <functional>
#include <random>
#include <vector>

#include "selection/selector.h"
#include "selection/selector_preparation.h"

namespace david303ttl::wfcTTL::selection::detail {

class Picks
{
  public:
    explicit Picks(const PreparedInputs &prepared, std::function<bool()> cancelRequested = {});

    void add(size_t candidate);
    void remove(size_t candidate);

    [[nodiscard]] const PreparedInputs &inputs() const noexcept { return prepared_; }
    [[nodiscard]] size_t size() const noexcept { return picked_.size(); }
    [[nodiscard]] bool contains(size_t candidate) const noexcept { return isPicked_[candidate]; }
    [[nodiscard]] const std::vector<int> &perBin() const noexcept { return perBin_; }
    [[nodiscard]] const std::vector<size_t> &candidates() const noexcept { return picked_; }
    [[nodiscard]] std::vector<size_t> inSourceOrder() const;
    [[nodiscard]] float closestPairSimilarity() const noexcept { return closestPairSimilarity_; }

    [[nodiscard]] float nearest(size_t candidate) const noexcept { return nearestPick_[candidate]; }
    [[nodiscard]] bool cancelled();

  private:
    const PreparedInputs &prepared_;
    std::vector<size_t> picked_;
    std::vector<std::vector<float>> similarityRows_;
    std::vector<float> nearestPick_;
    std::vector<bool> isPicked_;
    std::vector<int> perBin_;
    float closestPairSimilarity_{0.0f};
    std::function<bool()> cancelRequested_;
    bool cancelled_{false};
};

void selectThresholdUnique(Picks &picks, const Config &config, int maxSelectable, std::mt19937 &rng);

void selectMaxMin(Picks &picks, int maxSelectable, std::mt19937 &rng);

}

#endif
