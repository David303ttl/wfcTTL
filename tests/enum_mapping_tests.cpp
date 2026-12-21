// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include "core/enum_mapping.h"

namespace detection = david303ttl::wfcTTL::detection;
namespace selection = david303ttl::wfcTTL::selection;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace enum_mapping = david303ttl::wfcTTL::core::enum_mapping;

namespace {

template <typename Enum, typename Parse>
void requireSettingsRoundTrip(std::initializer_list<Enum> values, Parse parse)
{
    for (const auto value : values)
    {
        const auto text = enum_mapping::toString(value, enum_mapping::StringStyle::SettingsPascalCase);
        REQUIRE_FALSE(text.empty());
        REQUIRE(parse(text) == value);
    }
    REQUIRE_FALSE(parse("unknown").has_value());
}

}

TEST_CASE("Every enum value round-trips through its settings spelling and unknown text is rejected",
          "[core][enum-mapping]")
{
    requireSettingsRoundTrip({detection::Mode::Analysis, detection::Mode::ScwLibrary, detection::Mode::AllScw},
                             enum_mapping::parseDetectionMode);
    requireSettingsRoundTrip({detection::ZeroCrossingMode::Pos, detection::ZeroCrossingMode::Neg,
                              detection::ZeroCrossingMode::Auto},
                             enum_mapping::parseZeroCrossingMode);
    requireSettingsRoundTrip({selection::Strategy::ThresholdUnique, selection::Strategy::MaxMin},
                             enum_mapping::parseSelectionStrategy);
    requireSettingsRoundTrip({selection::BalanceAxis::SpectralCentroid, selection::BalanceAxis::F0,
                              selection::BalanceAxis::OddEven, selection::BalanceAxis::Hybrid},
                             enum_mapping::parseBalanceAxis);
    requireSettingsRoundTrip({exporting::ResamplerPolicy::HighQualityBandlimited,
                              exporting::ResamplerPolicy::LinearFallback},
                             enum_mapping::parseResamplerPolicy);
    requireSettingsRoundTrip({exporting::DitherMode::Tpdf, exporting::DitherMode::None},
                             enum_mapping::parseDitherMode);

    using enum_mapping::StringStyle;
    REQUIRE(enum_mapping::toString(detection::Mode::ScwLibrary, StringStyle::SnapshotSnakeCase) == "scw_library");
    REQUIRE(enum_mapping::toString(selection::Strategy::MaxMin, StringStyle::DisplayLabel) == "Max-Min");
}
