// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMAND_UTILS_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMAND_UTILS_H

#include <filesystem>
#include <functional>
#include <span>
#include <vector>

#include "core/result.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline {

[[nodiscard]] core::Result<std::vector<selection::Candidate>>
makeSelectionCandidates(const detection::DetectionResult &detectionResult, std::span<const float> mono,
                        const std::function<bool()> &cancelRequested = {});

[[nodiscard]] std::vector<exporting::CycleInput>
makeExportCycles(std::span<const float> mono, const detection::DetectionResult &detectionResult,
                 const selection::Result &selectionResult, const std::filesystem::path &sourceFile);

}

#endif
