// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <limits>
#include <string>

#include "core/numeric_utils.h"

namespace core = david303ttl::wfcTTL::core;

TEST_CASE("parseInteger accepts strict signed values within caller-controlled bounds",
          "[core][numeric][parse]")
{
    const auto parsed = core::parseInteger<int>("42", 0);
    REQUIRE(parsed.has_value());
    REQUIRE(*parsed == 42);

    const auto signedValue = core::parseInteger<int>("-4", -5);
    REQUIRE(signedValue.has_value());
    REQUIRE(*signedValue == -4);
    REQUIRE_FALSE(core::parseInteger<int>("-4", -3).has_value());

    const auto overflowText = std::to_string(static_cast<long long>(std::numeric_limits<int>::max()) + 1LL);
    REQUIRE_FALSE(core::parseInteger<int>("", 0).has_value());
    REQUIRE_FALSE(core::parseInteger<int>(" 42", 0).has_value());
    REQUIRE_FALSE(core::parseInteger<int>("42x", 0).has_value());
    REQUIRE_FALSE(core::parseInteger<int>("41", 42).has_value());
    REQUIRE_FALSE(core::parseInteger<int>(overflowText, std::numeric_limits<int>::min()).has_value());
}
