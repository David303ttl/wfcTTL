// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <cmath>
#include <vector>

#include "dsp/primitives.h"
#include "dsp/simd.h"

namespace dsp = david303ttl::wfcTTL::dsp;

TEST_CASE("SIMD dispatch honors capabilities and matches scalar results", "[simd]")
{
    const auto disabled = dsp::makeDispatch(false);
    REQUIRE(disabled.backend == dsp::SimdBackend::Scalar);
    REQUIRE_FALSE(disabled.simdEnabled);
    const auto enabled = dsp::makeDispatch(true);
    const auto caps = dsp::detectCpuCapabilities();
    REQUIRE(enabled.simdEnabled == caps.avx2);
    REQUIRE((enabled.backend == dsp::SimdBackend::Avx2) == caps.avx2);

    std::vector<float> fixture(257);
    for (size_t index = 0; index < fixture.size(); ++index)
    {
        fixture[index] = std::sin(static_cast<float>(index) * 0.173f) * 0.75f;
    }
    const dsp::Dispatch scalar{false, false, dsp::SimdBackend::Scalar};
    const auto runtime = dsp::makeDispatch(true);
    REQUIRE(dsp::sum(fixture, scalar) == Approx(dsp::sum(fixture, runtime)).margin(1.0e-4f));
    REQUIRE(dsp::sumSquares(fixture, scalar) == Approx(dsp::sumSquares(fixture, runtime)).margin(1.0e-3f));

    std::vector<float> scalarCentered(fixture.size(), 0.0f);
    std::vector<float> runtimeCentered(fixture.size(), 0.0f);
    dsp::subtract(fixture, 0.25f, scalarCentered, scalar);
    dsp::subtract(fixture, 0.25f, runtimeCentered, runtime);
    for (size_t index = 0; index < fixture.size(); ++index)
    {
        REQUIRE(runtimeCentered[index] == Approx(scalarCentered[index]).margin(1.0e-6f));
    }
}
