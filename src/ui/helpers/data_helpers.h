// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_DATA_HELPERS_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_DATA_HELPERS_H

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/preview_request.h"
#include "ui/operations/operation_data.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui {
struct MainPanel;

namespace helpers {

struct CycleDisplayFeatures
{
    int cycleId{-1};
    std::optional<float> centroidHz;
    std::optional<float> f0Hz;
    std::optional<float> rms;
};

struct DataHelpers
{
    [[nodiscard]] static std::optional<operations::CycleSourceSnapshot> buildCycleSourceSnapshot(MainPanel &panel);
    [[nodiscard]] static std::vector<operations::LibraryCycleSource> libraryCyclesForChain(const MainPanel &panel);
    [[nodiscard]] static std::optional<int> parseCycleId(const std::string &label);
    [[nodiscard]] static std::optional<CycleDisplayFeatures> resolveCycleDisplayFeatures(const MainPanel &panel,
                                                                                          int cycleId);
    [[nodiscard]] static std::optional<CycleDisplayFeatures> resolveChainRefDisplayFeatures(const MainPanel &panel,
                                                                                             const std::string &chainRef);
    [[nodiscard]] static std::string formatCycleDisplayLabel(const CycleDisplayFeatures &features);
    [[nodiscard]] static std::unordered_map<std::string, ChainCycleSortFeatures>
    buildChainSortFeatureMap(const MainPanel &panel);
    [[nodiscard]] static bool resolveFocusedLibraryCycleSamples(MainPanel &panel, std::vector<float> &samples,
                                                                int &sampleRate, std::filesystem::path &sourcePath);
    [[nodiscard]] static std::vector<float> focusedCycleSamples(MainPanel &panel);
    [[nodiscard]] static std::optional<app::PreviewRequest> focusedCyclePreviewRequest(MainPanel &panel);
    [[nodiscard]] static std::optional<app::PreviewRequest> chainCyclePreviewRequest(MainPanel &panel,
                                                                                    const std::string &chainRef);
    [[nodiscard]] static int focusedCycleSampleRate(MainPanel &panel);
};

}
}

#endif
