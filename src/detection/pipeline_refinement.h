// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_PIPELINE_REFINEMENT_H
#define DAVID303TTL_WFCTTL_DETECTION_PIPELINE_REFINEMENT_H

#include <vector>
#include <functional>

#include "detection/detector.h"
#include "detection/detector_internal.h"

namespace david303ttl::wfcTTL::detection::pipeline {

[[nodiscard]] core::Result<detail::BoundaryWalkResult> walkVoicedRunBoundaries(
    const std::vector<std::vector<detail::VoicedRun>> &runsByRegion,
    const std::vector<std::vector<int>> &anchorsByRegion,
    const Config &config, const std::function<bool()> &cancelRequested = {});

}

#endif
