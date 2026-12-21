// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_MAIN_PANEL_UI_IDS_H
#define DAVID303TTL_WFCTTL_UI_MAIN_PANEL_UI_IDS_H

#include <string>

#include "detection/detector.h"
#include "export/packager.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::ui::panel_ids {

constexpr int kDetectModeAnalysisItemId = 1;
constexpr int kDetectModeScwLibraryItemId = 2;
constexpr int kDetectModeAllScwItemId = 3;

constexpr int kSelectionStrategyThresholdUniqueItemId = 10;
constexpr int kSelectionStrategyMaxMinItemId = 11;
constexpr int kDetectionZcModePosItemId = 20;
constexpr int kDetectionZcModeNegItemId = 21;
constexpr int kDetectionZcModeAutoItemId = 22;
constexpr int kSelectionBalanceBySpectralCentroidItemId = 40;
constexpr int kSelectionBalanceByF0ItemId = 41;
constexpr int kSelectionBalanceByOddEvenItemId = 42;
constexpr int kSelectionBalanceByHybridItemId = 43;
constexpr int kExportResamplerHighQualityItemId = 50;
constexpr int kExportResamplerLinearFallbackItemId = 51;
constexpr int kExportDitherTpdfItemId = 60;
constexpr int kExportDitherNoneItemId = 61;

static_assert(kDetectModeAnalysisItemId < kDetectModeScwLibraryItemId);
static_assert(kDetectModeScwLibraryItemId < kDetectModeAllScwItemId);
static_assert(kSelectionStrategyThresholdUniqueItemId < kSelectionStrategyMaxMinItemId);
static_assert(kDetectionZcModePosItemId < kDetectionZcModeNegItemId);
static_assert(kSelectionBalanceBySpectralCentroidItemId < kSelectionBalanceByF0ItemId);
static_assert(kSelectionBalanceByF0ItemId < kSelectionBalanceByOddEvenItemId);
static_assert(kSelectionBalanceByOddEvenItemId < kSelectionBalanceByHybridItemId);
static_assert(kDetectModeAllScwItemId < kSelectionStrategyThresholdUniqueItemId);
static_assert(kSelectionStrategyMaxMinItemId < kDetectionZcModePosItemId);
static_assert(kDetectionZcModeAutoItemId < kSelectionBalanceBySpectralCentroidItemId);
static_assert(kSelectionBalanceByHybridItemId < kExportResamplerHighQualityItemId);

inline int detectModeToItemId(const detection::Mode mode) noexcept
{
    switch (mode)
    {
    case detection::Mode::Analysis:
        return kDetectModeAnalysisItemId;
    case detection::Mode::ScwLibrary:
        return kDetectModeScwLibraryItemId;
    case detection::Mode::AllScw:
        return kDetectModeAllScwItemId;
    }
    return kDetectModeAnalysisItemId;
}

inline detection::Mode detectModeFromItemId(const int itemId) noexcept
{
    if (itemId == kDetectModeScwLibraryItemId)
    {
        return detection::Mode::ScwLibrary;
    }
    if (itemId == kDetectModeAllScwItemId)
    {
        return detection::Mode::AllScw;
    }
    return detection::Mode::Analysis;
}

inline int strategyToItemId(const selection::Strategy strategy) noexcept
{
    switch (strategy)
    {
    case selection::Strategy::ThresholdUnique:
        return kSelectionStrategyThresholdUniqueItemId;
    case selection::Strategy::MaxMin:
        return kSelectionStrategyMaxMinItemId;
    }
    return kSelectionStrategyThresholdUniqueItemId;
}

inline selection::Strategy strategyFromItemId(const int itemId) noexcept
{
    if (itemId == kSelectionStrategyMaxMinItemId)
    {
        return selection::Strategy::MaxMin;
    }
    return selection::Strategy::ThresholdUnique;
}

inline int zcModeToItemId(const detection::ZeroCrossingMode mode) noexcept
{
    switch (mode)
    {
    case detection::ZeroCrossingMode::Pos:
        return kDetectionZcModePosItemId;
    case detection::ZeroCrossingMode::Neg:
        return kDetectionZcModeNegItemId;
    case detection::ZeroCrossingMode::Auto:
        return kDetectionZcModeAutoItemId;
    }
    return kDetectionZcModeAutoItemId;
}

inline detection::ZeroCrossingMode zcModeFromItemId(const int itemId) noexcept
{
    if (itemId == kDetectionZcModePosItemId)
    {
        return detection::ZeroCrossingMode::Pos;
    }
    if (itemId == kDetectionZcModeNegItemId)
    {
        return detection::ZeroCrossingMode::Neg;
    }
    return detection::ZeroCrossingMode::Auto;
}

inline int balanceAxisToItemId(const selection::BalanceAxis axis) noexcept
{
    switch (axis)
    {
    case selection::BalanceAxis::SpectralCentroid:
        return kSelectionBalanceBySpectralCentroidItemId;
    case selection::BalanceAxis::F0:
        return kSelectionBalanceByF0ItemId;
    case selection::BalanceAxis::OddEven:
        return kSelectionBalanceByOddEvenItemId;
    case selection::BalanceAxis::Hybrid:
        return kSelectionBalanceByHybridItemId;
    }
    return kSelectionBalanceBySpectralCentroidItemId;
}

inline selection::BalanceAxis balanceAxisFromItemId(const int itemId) noexcept
{
    if (itemId == kSelectionBalanceByF0ItemId)
    {
        return selection::BalanceAxis::F0;
    }
    if (itemId == kSelectionBalanceByOddEvenItemId)
    {
        return selection::BalanceAxis::OddEven;
    }
    if (itemId == kSelectionBalanceByHybridItemId)
    {
        return selection::BalanceAxis::Hybrid;
    }
    return selection::BalanceAxis::SpectralCentroid;
}

inline int resamplerPolicyToItemId(const exporting::ResamplerPolicy policy) noexcept
{
    return policy == exporting::ResamplerPolicy::LinearFallback ? kExportResamplerLinearFallbackItemId
                                                                 : kExportResamplerHighQualityItemId;
}

inline exporting::ResamplerPolicy resamplerPolicyFromItemId(const int itemId) noexcept
{
    return itemId == kExportResamplerLinearFallbackItemId ? exporting::ResamplerPolicy::LinearFallback
                                                           : exporting::ResamplerPolicy::HighQualityBandlimited;
}

inline int ditherModeToItemId(const exporting::DitherMode mode) noexcept
{
    return mode == exporting::DitherMode::None ? kExportDitherNoneItemId : kExportDitherTpdfItemId;
}

inline exporting::DitherMode ditherModeFromItemId(const int itemId) noexcept
{
    return itemId == kExportDitherNoneItemId ? exporting::DitherMode::None : exporting::DitherMode::Tpdf;
}

}

#endif
