// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_DATA_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_DATA_H

#include <filesystem>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/audio_buffer.h"
#include "core/constants.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "selection/selector.h"
#include "ui/min_max_pyramid.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui::operations {

struct AnalysisData
{
    core::AudioBuffer input;
    std::shared_ptr<const MinMaxPyramid> overview;
    detection::DetectionResult detection;
    std::filesystem::path sourcePath;
    std::vector<std::string> stableCycleIds;
    std::int64_t sourceStartSample{0};
    std::optional<DetectionSettings> detectorSettings;
    std::optional<std::int64_t> regionEndSample;
};

struct CycleSourceItem
{
    int cycleId{0};
    std::string stableKey;
    std::string libraryKey;
    std::filesystem::path sourcePath;
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    int sampleRate{core::constants::kDefaultSampleRate};
    bool featuresNeedRefresh{false};
    bool excluded{false};
    exporting::CycleFeatures features;
    std::vector<float> samples;
};

[[nodiscard]] inline selection::Candidate makeSelectionCandidate(const CycleSourceItem &item, const int originalIndex)
{
    selection::Candidate candidate;
    candidate.originalIndex = originalIndex;
    candidate.spectralCentroidHz = item.features.spectralCentroidHz;
    candidate.f0Hz = item.features.f0Hz;
    candidate.oddEvenRatio = item.features.oddEvenRatio;
    candidate.confidence = 1.0f;
    candidate.samples = item.samples;
    return candidate;
}

struct CycleSourceSnapshot
{
    std::vector<CycleSourceItem> items;
};

struct LibraryCycleSource
{
    std::string key;
    int cycleId{0};
    std::filesystem::path wavPath;
    std::filesystem::path sourceFile;
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    exporting::CycleFeatures features;
};

[[nodiscard]] inline std::optional<core::Error> refreshCycleFeatures(std::vector<CycleSourceItem> &items,
                                                                     const DetectionSettings &detectionSettings,
                                                                     const std::function<bool()> &shouldCancel)
{
    for (auto &item : items)
    {
        if (shouldCancel())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        if (!item.featuresNeedRefresh)
        {
            continue;
        }

        const auto refreshed = detection::analyzeCycleFeatures(item.samples, item.sampleRate,
                                                               detectionSettings.toDetectorConfig(item.sampleRate));
        if (!refreshed)
        {
            return refreshed.error();
        }

        item.features.spectralCentroidHz = refreshed.value().spectralCentroidHz;
        item.features.f0Hz = refreshed.value().estimatedF0Hz;
        item.features.rms = refreshed.value().rms;
        item.features.spectralFlatness = refreshed.value().spectralFlatness;
        item.features.oddEvenRatio = refreshed.value().oddEvenRatio;
        item.features.spectralRolloffHz = refreshed.value().spectralRolloffHz;
        item.features.spectralBandwidthHz = refreshed.value().spectralBandwidthHz;
        item.featuresNeedRefresh = false;
    }
    return std::nullopt;
}

}

#endif
