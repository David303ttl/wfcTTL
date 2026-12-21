// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_TYPES_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_TYPES_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui {

enum class WorkflowTab
{
    Import,
    DetectAnalyze,
    CycleLibrary,
    ChainExport
};

enum class ProductTab
{
    DetectAnalyze,
    ChainExport
};

struct TierState
{
    SettingsTier detectAnalyzeTier{SettingsTier::Basic};
    SettingsTier chainExportTier{SettingsTier::Basic};

    [[nodiscard]] bool operator==(const TierState& other) const noexcept
    {
        return detectAnalyzeTier == other.detectAnalyzeTier && chainExportTier == other.chainExportTier;
    }

    [[nodiscard]] bool operator!=(const TierState& other) const noexcept
    {
        return !(*this == other);
    }
};

struct CycleCuration
{
    bool isGood{true};
    std::string notes;
};

using CycleSpanMap = std::unordered_map<std::string, std::pair<int, int>>;
using CycleCurationMap = std::unordered_map<std::string, CycleCuration>;

struct DetectedCycleCandidate
{
    std::string cycleId;
    int startSample{0};
    int endSample{0};
};

struct DetectionCandidateSet
{
    int sourceLengthSamples{0};
    std::vector<DetectedCycleCandidate> candidates;
};

}

#endif
