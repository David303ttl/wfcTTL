// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_ENUM_MAPPING_H
#define DAVID303TTL_WFCTTL_CORE_ENUM_MAPPING_H

#include <optional>
#include <string_view>

#include "detection/detector.h"
#include "export/packager.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::core::enum_mapping {

enum class StringStyle
{
    SettingsPascalCase,
    SnapshotSnakeCase,
    DisplayLabel
};


[[nodiscard]] std::string_view toString(detection::Mode value, StringStyle style) noexcept;
[[nodiscard]] std::optional<detection::Mode> parseDetectionMode(std::string_view text) noexcept;

[[nodiscard]] std::string_view toString(detection::ZeroCrossingMode value, StringStyle style) noexcept;
[[nodiscard]] std::optional<detection::ZeroCrossingMode> parseZeroCrossingMode(std::string_view text) noexcept;

[[nodiscard]] std::string_view toString(selection::Strategy value, StringStyle style) noexcept;
[[nodiscard]] std::optional<selection::Strategy> parseSelectionStrategy(std::string_view text) noexcept;

[[nodiscard]] std::string_view toString(selection::BalanceAxis value, StringStyle style) noexcept;
[[nodiscard]] std::optional<selection::BalanceAxis> parseBalanceAxis(std::string_view text) noexcept;

[[nodiscard]] std::string_view toString(exporting::ResamplerPolicy value, StringStyle style) noexcept;
[[nodiscard]] std::optional<exporting::ResamplerPolicy> parseResamplerPolicy(std::string_view text) noexcept;

[[nodiscard]] std::string_view toString(exporting::DitherMode value, StringStyle style) noexcept;
[[nodiscard]] std::optional<exporting::DitherMode> parseDitherMode(std::string_view text) noexcept;

}

#endif
