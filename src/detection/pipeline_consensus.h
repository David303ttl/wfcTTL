// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_PIPELINE_CONSENSUS_H
#define DAVID303TTL_WFCTTL_DETECTION_PIPELINE_CONSENSUS_H

#include <array>
#include <functional>
#include <vector>

#include "detection/detection_method_adapters.h"
#include "detection/detector.h"
#include "detection/detector_internal.h"

namespace david303ttl::wfcTTL::detection::pipeline {

struct FrameConsensusEvaluation
{
    bool hasValidAcRef{false};
    float medianPeriod{0.0f};
    float score{0.0f};
    int agreeingCount{0};
    std::array<bool, constants::kDefaultMethodCount> agrees{};
    float periodSpreadSamples{0.0f};
};

[[nodiscard]] std::array<float, constants::kDefaultMethodCount>
enabledMethodWeights(const Config &config) noexcept;

[[nodiscard]] FrameConsensusEvaluation
evaluateFrameConsensus(const detail::FrameVotes &frame, const Config &config);

[[nodiscard]] core::Result<detail::ConsensusResult> buildPeriodConsensus(
    const std::vector<detail::RegionFrameVotes> &regionFrames, const Config &config,
    const std::function<bool()> &cancelRequested = {});

}

#endif
