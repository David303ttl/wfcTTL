// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <cstddef>
#include <array>
#include <utility>

#include "ui/main-panel_ui_ids.h"

namespace panel_ids = david303ttl::wfcTTL::ui::panel_ids;
namespace detection = david303ttl::wfcTTL::detection;
namespace selection = david303ttl::wfcTTL::selection;

namespace {
constexpr int kInvalidItemId = -1;
constexpr int kOutOfRangeItemId = 99;

constexpr std::array<std::pair<detection::Mode, int>, 3> kDetectModeCases{{
    {detection::Mode::Analysis, panel_ids::kDetectModeAnalysisItemId},
    {detection::Mode::ScwLibrary, panel_ids::kDetectModeScwLibraryItemId},
    {detection::Mode::AllScw, panel_ids::kDetectModeAllScwItemId}}};

constexpr std::array<std::pair<detection::ZeroCrossingMode, int>, 3> kZcModeCases{{
    {detection::ZeroCrossingMode::Pos, panel_ids::kDetectionZcModePosItemId},
    {detection::ZeroCrossingMode::Neg, panel_ids::kDetectionZcModeNegItemId},
    {detection::ZeroCrossingMode::Auto, panel_ids::kDetectionZcModeAutoItemId}}};

constexpr std::array<std::pair<selection::Strategy, int>, 2> kStrategyCases{{
    {selection::Strategy::ThresholdUnique, panel_ids::kSelectionStrategyThresholdUniqueItemId},
    {selection::Strategy::MaxMin, panel_ids::kSelectionStrategyMaxMinItemId}}};

constexpr std::array<std::pair<selection::BalanceAxis, int>, 4> kBalanceAxisCases{{
    {selection::BalanceAxis::SpectralCentroid, panel_ids::kSelectionBalanceBySpectralCentroidItemId},
    {selection::BalanceAxis::F0, panel_ids::kSelectionBalanceByF0ItemId},
    {selection::BalanceAxis::OddEven, panel_ids::kSelectionBalanceByOddEvenItemId},
    {selection::BalanceAxis::Hybrid, panel_ids::kSelectionBalanceByHybridItemId}}};

template <typename EnumType, std::size_t N, typename ToItemIdFn, typename FromItemIdFn>
void requireMappingFamily(const std::array<std::pair<EnumType, int>, N> &cases, ToItemIdFn &&toItemId,
                          FromItemIdFn &&fromItemId, const EnumType fallback)
{
    for (const auto &[enumValue, itemId] : cases)
    {
        REQUIRE(toItemId(enumValue) == itemId);
        REQUIRE(fromItemId(itemId) == enumValue);
    }

    REQUIRE(fromItemId(kInvalidItemId) == fallback);
    REQUIRE(fromItemId(kOutOfRangeItemId) == fallback);
}

}

TEST_CASE("panel_ids mappings round-trip and fall back for unknown item ids", "[ui][panel_ids]")
{
    requireMappingFamily(kDetectModeCases, panel_ids::detectModeToItemId, panel_ids::detectModeFromItemId,
                         detection::Mode::Analysis);
    requireMappingFamily(kZcModeCases, panel_ids::zcModeToItemId, panel_ids::zcModeFromItemId,
                         detection::ZeroCrossingMode::Auto);
    requireMappingFamily(kStrategyCases, panel_ids::strategyToItemId, panel_ids::strategyFromItemId,
                         selection::Strategy::ThresholdUnique);
    requireMappingFamily(kBalanceAxisCases, panel_ids::balanceAxisToItemId, panel_ids::balanceAxisFromItemId,
                         selection::BalanceAxis::SpectralCentroid);
}
