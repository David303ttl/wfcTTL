// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "selection/selector.h"

#include <cmath>

namespace david303ttl::wfcTTL::selection {

namespace {

constexpr float kMinimumFrequencyHz = 0.0f;

bool validRatio(const float value) noexcept
{
    return std::isfinite(value) && value >= core::constants::kSelectionRangeMin &&
           value <= core::constants::kSelectionRangeMax;
}

}

bool isValidFrequencyRange(const std::optional<std::pair<float, float>> &range) noexcept
{
    return !range || (std::isfinite(range->first) && std::isfinite(range->second) &&
                      range->first >= kMinimumFrequencyHz && range->first <= range->second);
}

core::Result<void> validateConfig(const Config &config) noexcept
{
    if (!validRatio(config.similarityLimit))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Similarity limit must be between 0 and 1."};
    }
    const auto &rules = config.prefilterRules;
    if (rules.minConfidence && !validRatio(*rules.minConfidence))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Min confidence must be between 0 and 1."};
    }
    if (!isValidFrequencyRange(rules.centroidRangeHz))
    {
        return core::Error{core::ErrorCode::InvalidArgument,
                           "Centroid range must be two nonnegative frequencies, low then high."};
    }
    if (!isValidFrequencyRange(rules.f0RangeHz))
    {
        return core::Error{core::ErrorCode::InvalidArgument,
                           "F0 range must be two nonnegative frequencies, low then high."};
    }
    return {};
}

}
