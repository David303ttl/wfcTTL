// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/enum_mapping.h"

#include <array>

namespace david303ttl::wfcTTL::core::enum_mapping {
namespace {

template <typename Enum>
struct MappingRow
{
    Enum value;
    std::string_view settings;
    std::string_view snapshot;
    std::string_view display;
};

template <typename Enum>
[[nodiscard]] constexpr std::string_view spelling(const MappingRow<Enum> &row, const StringStyle style) noexcept
{
    switch (style)
    {
    case StringStyle::SettingsPascalCase:
        return row.settings;
    case StringStyle::SnapshotSnakeCase:
        return row.snapshot;
    case StringStyle::DisplayLabel:
        return row.display;
    }
    return row.settings;
}

template <typename Enum, size_t N>
[[nodiscard]] constexpr std::string_view toStringMapped(const Enum value, const StringStyle style,
                                                        const std::array<MappingRow<Enum>, N> &rows) noexcept
{
    for (const auto &row : rows)
    {
        if (row.value == value)
        {
            return spelling(row, style);
        }
    }
    return {};
}

template <typename Enum, size_t N>
[[nodiscard]] constexpr std::optional<Enum> parseMapped(const std::string_view text,
                                                        const std::array<MappingRow<Enum>, N> &rows) noexcept
{
    for (const auto &row : rows)
    {
        if (row.settings == text)
        {
            return row.value;
        }
    }
    return std::nullopt;
}

constexpr std::array<MappingRow<detection::Mode>, 3U> kDetectionModeRows{
    MappingRow<detection::Mode>{
        detection::Mode::Analysis, "Analysis", "analysis", "Analysis"},
    MappingRow<detection::Mode>{
        detection::Mode::ScwLibrary, "ScwLibrary", "scw_library", "SCW Library"},
    MappingRow<detection::Mode>{
        detection::Mode::AllScw, "AllScw", "all_scw", "All SCW"},
};

constexpr std::array<MappingRow<detection::ZeroCrossingMode>, 3U> kZeroCrossingRows{
    MappingRow<detection::ZeroCrossingMode>{
        detection::ZeroCrossingMode::Pos, "Pos", "pos", "Pos"},
    MappingRow<detection::ZeroCrossingMode>{
        detection::ZeroCrossingMode::Neg, "Neg", "neg", "Neg"},
    MappingRow<detection::ZeroCrossingMode>{
        detection::ZeroCrossingMode::Auto, "Auto", "auto", "Auto"},
};

constexpr std::array<MappingRow<selection::Strategy>, 2U> kSelectionStrategyRows{
    MappingRow<selection::Strategy>{
        selection::Strategy::ThresholdUnique,
        "ThresholdUnique",
        "threshold_unique",
        "Threshold Unique"},
    MappingRow<selection::Strategy>{
        selection::Strategy::MaxMin,
        "MaxMin",
        "max_min",
        "Max-Min"},
};

constexpr std::array<MappingRow<selection::BalanceAxis>, 4U> kBalanceAxisRows{
    MappingRow<selection::BalanceAxis>{
        selection::BalanceAxis::SpectralCentroid,
        "SpectralCentroid",
        "spectral_centroid",
        "Spectral centroid"},
    MappingRow<selection::BalanceAxis>{
        selection::BalanceAxis::F0, "F0", "f0", "F0"},
    MappingRow<selection::BalanceAxis>{
        selection::BalanceAxis::OddEven, "OddEven", "odd_even", "Odd/Even"},
    MappingRow<selection::BalanceAxis>{
        selection::BalanceAxis::Hybrid, "Hybrid", "hybrid", "Hybrid"},
};

constexpr std::array<MappingRow<exporting::ResamplerPolicy>, 2U> kResamplerPolicyRows{
    MappingRow<exporting::ResamplerPolicy>{
        exporting::ResamplerPolicy::HighQualityBandlimited,
        "HighQualityBandlimited",
        "hq_bandlimited",
        "HQ bandlimited"},
    MappingRow<exporting::ResamplerPolicy>{
        exporting::ResamplerPolicy::LinearFallback,
        "LinearFallback",
        "linear_fallback",
        "Linear fallback"},
};

constexpr std::array<MappingRow<exporting::DitherMode>, 2U> kDitherModeRows{
    MappingRow<exporting::DitherMode>{
        exporting::DitherMode::Tpdf, "Tpdf", "tpdf", "TPDF"},
    MappingRow<exporting::DitherMode>{
        exporting::DitherMode::None, "None", "none", "None"},
};

}

std::string_view toString(const detection::Mode value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kDetectionModeRows);
}

std::optional<detection::Mode> parseDetectionMode(const std::string_view text) noexcept
{
    return parseMapped(text, kDetectionModeRows);
}

std::string_view toString(const detection::ZeroCrossingMode value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kZeroCrossingRows);
}

std::optional<detection::ZeroCrossingMode> parseZeroCrossingMode(const std::string_view text) noexcept
{
    return parseMapped(text, kZeroCrossingRows);
}

std::string_view toString(const selection::Strategy value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kSelectionStrategyRows);
}

std::optional<selection::Strategy> parseSelectionStrategy(const std::string_view text) noexcept
{
    return parseMapped(text, kSelectionStrategyRows);
}

std::string_view toString(const selection::BalanceAxis value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kBalanceAxisRows);
}

std::optional<selection::BalanceAxis> parseBalanceAxis(const std::string_view text) noexcept
{
    return parseMapped(text, kBalanceAxisRows);
}

std::string_view toString(const exporting::ResamplerPolicy value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kResamplerPolicyRows);
}

std::optional<exporting::ResamplerPolicy> parseResamplerPolicy(const std::string_view text) noexcept
{
    return parseMapped(text, kResamplerPolicyRows);
}

std::string_view toString(const exporting::DitherMode value, const StringStyle style) noexcept
{
    return toStringMapped(value, style, kDitherModeRows);
}

std::optional<exporting::DitherMode> parseDitherMode(const std::string_view text) noexcept
{
    return parseMapped(text, kDitherModeRows);
}

}
