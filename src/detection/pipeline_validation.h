// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_PIPELINE_VALIDATION_H
#define DAVID303TTL_WFCTTL_DETECTION_PIPELINE_VALIDATION_H

#include <span>
#include <functional>
#include <vector>

#include "core/result.h"
#include "detection/detector.h"
#include "detection/detector_internal.h"

namespace david303ttl::wfcTTL::detection::pipeline {

using PipelineCycleBuild = david303ttl::wfcTTL::detection::detail::CycleBuild;

[[nodiscard]] core::Result<PipelineCycleBuild> validateCycles(
    std::span<const float> mono,
    std::span<const detail::CycleSpan> spans,
    int sampleRate,
    const Config &config,
    ValidationDiagnostics *diagnostics,
    const std::function<bool()> &cancelRequested = {});

}

#endif
