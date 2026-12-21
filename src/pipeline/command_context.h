// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMAND_CONTEXT_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMAND_CONTEXT_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/audio_buffer.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "pipeline/library_index.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline {

struct AnalysisWindow
{
    int64_t startSample{0};
    int64_t endSample{0};
};

struct CommandContext
{
    std::optional<core::AudioBuffer> input;
    std::filesystem::path sourcePath;

    detection::Mode detectionMode{detection::Mode::Analysis};
    detection::Config detectionConfig;
    selection::Config selectionConfig;
    exporting::PackagingConfig packagingConfig;
    uint64_t runSeed{0};
    uint64_t seedSelect{0};

    const CancellationToken *cancelToken{nullptr};
    std::optional<AnalysisWindow> analysisWindow;

    std::vector<float> monoBuffer;
    std::optional<detection::DetectionResult> detectionResult;
    std::optional<selection::Result> selectionResult;
    std::optional<exporting::PackageResult> packageResult;
};

struct CommandResult
{
    bool success{false};
    double elapsedMs{0.0};
};

}

#endif
