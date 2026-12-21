// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include "core/string_utils.h"

namespace core = david303ttl::wfcTTL::core;

TEST_CASE("String lowercasing handles identifiers and safe fallbacks", "[core][string]")
{
    REQUIRE(core::toLowerAscii("AbC-123_!?") == "abc-123_!?");
    REQUIRE(core::toLowerAscii("Already lower") == "already lower");
    REQUIRE(core::toLowerAscii("") == "");

    REQUIRE(core::toLowerAsciiSafeIdentifier("Sess_01-Alpha") == "sess_01-alpha");
    REQUIRE(core::toLowerAsciiSafeIdentifier("Session Name!") == "session_name");
    REQUIRE(core::toLowerAsciiSafeIdentifier("") == "id");
    REQUIRE(core::toLowerAsciiSafeIdentifier("___") == "id");
    REQUIRE(core::toLowerAsciiSafeIdentifier("!!!", "fallback") == "fallback");
}
