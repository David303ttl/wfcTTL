// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#define CATCH_CONFIG_RUNNER
#include "catch2/catch2.hpp"

int main(int argc, char *argv[])
{
    return Catch::Session().run(argc, argv);
}
