// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <array>
#include <cmath>
#include <limits>

#include "dsp/fft.h"

namespace core = david303ttl::wfcTTL::core;
namespace dsp = david303ttl::wfcTTL::dsp;

TEST_CASE("Spectral analyzer validates input and computes deterministic features", "[spectral]")
{
    REQUIRE_FALSE(dsp::FftPlan::create(1000));

    const auto analyzer = dsp::SpectralAnalyzer::create(1024, 48000);
    REQUIRE(analyzer);
    REQUIRE(analyzer.value().window().size() == 1024U);
    REQUIRE(analyzer.value().window().front() == Approx(0.0f));

    std::vector<float> frame(1024, 0.0f);
    for (size_t index = 0; index < frame.size(); ++index)
    {
        frame[index] = std::sin(6.28318530717958647692f * 440.0f * static_cast<float>(index) / 48000.0f);
    }
    dsp::WorkBuffer workBuffer;
    const auto first = analyzer.value().analyze(frame, workBuffer);
    REQUIRE(first);
    const auto second = analyzer.value().analyze(frame, workBuffer);
    REQUIRE(second);
    REQUIRE(second.value().centroidHz == Approx(first.value().centroidHz).margin(1.0e-6f));
    REQUIRE(second.value().flatness == Approx(first.value().flatness).margin(1.0e-6f));
    REQUIRE(second.value().rolloffHz == Approx(first.value().rolloffHz).margin(1.0e-6f));
    REQUIRE(first.value().centroidHz == Approx(440.0f).margin(120.0f));
    REQUIRE(first.value().flatness < 0.3f);
    REQUIRE(first.value().rolloffHz < 1000.0f);

    const auto small = dsp::SpectralAnalyzer::create(8, 48000, dsp::WindowType::Hamming);
    REQUIRE(small);
    const auto invalid = small.value().analyze(
        std::array<float, 8>{0.0f, 0.0f, 0.0f, std::numeric_limits<float>::quiet_NaN(),
                             0.0f, 0.0f, 0.0f, 0.0f},
        workBuffer);
    REQUIRE_FALSE(invalid);
    REQUIRE(core::toString(invalid.error().code) == "INVALID_AUDIO");
}
