// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_MIN_MAX_PYRAMID_H
#define DAVID303TTL_WFCTTL_UI_MIN_MAX_PYRAMID_H

#include <cstddef>
#include <memory>
#include <vector>

namespace david303ttl::wfcTTL::ui
{

class MinMaxPyramid
{
  public:
    struct Range
    {
        float minValue{0.0f};
        float maxValue{0.0f};
    };

    explicit MinMaxPyramid(std::shared_ptr<const std::vector<float>> samples);
    [[nodiscard]] const auto &samples() const noexcept { return samples_; }

    [[nodiscard]] Range query(size_t first, size_t last) const noexcept;

  private:
    std::shared_ptr<const std::vector<float>> samples_;
    std::vector<std::vector<Range>> levels_;
};

}

#endif
