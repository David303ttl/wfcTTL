// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/min_max_pyramid.h"

#include <algorithm>
#include <limits>
#include <span>
#include <utility>

namespace david303ttl::wfcTTL::ui
{

namespace
{
constexpr size_t kFanout = 16;
constexpr float kNoMin = std::numeric_limits<float>::max();
constexpr float kNoMax = std::numeric_limits<float>::lowest();

using Range = MinMaxPyramid::Range;

[[nodiscard]] Range summarize(const std::span<const float> values) noexcept
{
    auto minValue = kNoMin;
    auto maxValue = kNoMax;
    for (const auto value : values)
    {
        minValue = std::min(minValue, value);
        maxValue = std::max(maxValue, value);
    }
    return {minValue, maxValue};
}

[[nodiscard]] Range summarize(const std::span<const Range> values) noexcept
{
    auto minValue = kNoMin;
    auto maxValue = kNoMax;
    for (const auto &value : values)
    {
        minValue = std::min(minValue, value.minValue);
        maxValue = std::max(maxValue, value.maxValue);
    }
    return {minValue, maxValue};
}

template <typename Value>
[[nodiscard]] std::vector<Range> summarizeBlocks(const std::span<const Value> values)
{
    std::vector<Range> blocks((values.size() + kFanout - 1) / kFanout);
    for (size_t block = 0; block < blocks.size(); ++block)
    {
        const auto begin = block * kFanout;
        blocks[block] = summarize(values.subspan(begin, std::min(kFanout, values.size() - begin)));
    }
    return blocks;
}
}

MinMaxPyramid::MinMaxPyramid(std::shared_ptr<const std::vector<float>> samples)
    : samples_(std::move(samples))
{
    if (samples_ == nullptr || samples_->empty())
    {
        return;
    }

    levels_.push_back(summarizeBlocks<float>(*samples_));
    while (levels_.back().size() > 1)
    {
        levels_.push_back(summarizeBlocks<Range>(levels_.back()));
    }
}

Range MinMaxPyramid::query(const size_t first, const size_t last) const noexcept
{
    auto minValue = kNoMin;
    auto maxValue = kNoMax;
    const auto fold = [&](const size_t level, const size_t begin, const size_t end)
    {
        const auto part =
            level == 0
                ? summarize(std::span<const float>(*samples_).subspan(begin, end - begin))
                : summarize(std::span<const Range>(levels_[level - 1]).subspan(begin, end - begin));
        minValue = std::min(minValue, part.minValue);
        maxValue = std::max(maxValue, part.maxValue);
    };

    auto low = first;
    auto high = last;
    for (size_t level = 0;; ++level)
    {
        const auto alignedLow = (low + kFanout - 1) / kFanout;
        const auto alignedHigh = high / kFanout;
        if (alignedLow >= alignedHigh)
        {
            fold(level, low, high);
            break;
        }
        fold(level, low, alignedLow * kFanout);
        fold(level, alignedHigh * kFanout, high);
        low = alignedLow;
        high = alignedHigh;
    }
    return {minValue, maxValue};
}

}
