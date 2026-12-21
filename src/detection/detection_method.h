// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_DETECTION_METHOD_H
#define DAVID303TTL_WFCTTL_DETECTION_DETECTION_METHOD_H

#include <optional>
#include <span>
#include <string_view>

#include "core/result.h"

namespace david303ttl::wfcTTL::detection {

struct Config;

struct PeriodVote
{
    float periodSamples{0.0f};
    float confidence{0.0f};
};

struct DetectionMethodContext
{
    int sampleRate{0};

    const Config *config{nullptr};
};

class IDetectionMethod
{
  public:
    virtual ~IDetectionMethod() = default;

    [[nodiscard]] virtual std::string_view id() const noexcept = 0;

    [[nodiscard]] virtual core::Result<std::optional<PeriodVote>> estimatePeriod(
        std::span<const float> frame,
        const DetectionMethodContext &context) const = 0;
};

}

#endif
