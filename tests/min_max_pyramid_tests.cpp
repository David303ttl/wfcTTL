// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <random>
#include <vector>

#include "ui/min_max_pyramid.h"

namespace ui = david303ttl::wfcTTL::ui;

namespace
{

constexpr unsigned kSeed = 7U;
constexpr float kSampleExtent = 2.0f;
constexpr size_t kRandomSignalSize = 70'001;
constexpr int kRandomRangeCount = 2000;
constexpr std::array kExhaustiveSizes{1U, 2U, 15U, 16U, 17U, 255U, 256U, 257U};

[[nodiscard]] std::shared_ptr<const std::vector<float>> makeSignal(const size_t size,
                                                                   std::mt19937 &rng)
{
    std::uniform_real_distribution<float> value(-kSampleExtent, kSampleExtent);
    auto samples = std::make_shared<std::vector<float>>(size);
    std::generate(samples->begin(), samples->end(), [&] { return value(rng); });
    return samples;
}

void requireMatchesScan(const ui::MinMaxPyramid &pyramid, const std::vector<float> &samples,
                        const size_t first, const size_t last)
{
    const auto [lowest, highest] =
        std::minmax_element(samples.begin() + static_cast<std::ptrdiff_t>(first),
                            samples.begin() + static_cast<std::ptrdiff_t>(last));
    const auto range = pyramid.query(first, last);
    INFO("range [" << first << ", " << last << ")");
    REQUIRE(range.minValue == *lowest);
    REQUIRE(range.maxValue == *highest);
}

}

TEST_CASE("Min/max pyramid", "[ui][min_max_pyramid]")
{
    std::mt19937 rng(kSeed);

    SECTION("Every range of signals around block boundaries equals a scan")
    {
        for (const auto size : kExhaustiveSizes)
        {
            const auto samples = makeSignal(size, rng);
            const ui::MinMaxPyramid pyramid(samples);
            for (size_t first = 0; first < size; ++first)
            {
                for (size_t last = first + 1; last <= size; ++last)
                {
                    requireMatchesScan(pyramid, *samples, first, last);
                }
            }
        }
    }

    SECTION("Random ranges of a multi-level signal equal a scan")
    {
        const auto samples = makeSignal(kRandomSignalSize, rng);
        const ui::MinMaxPyramid pyramid(samples);
        std::uniform_int_distribution<size_t> position(0, kRandomSignalSize - 1);
        for (int i = 0; i < kRandomRangeCount; ++i)
        {
            const auto first = position(rng);
            const auto last = std::min(kRandomSignalSize, first + 1 + position(rng));
            requireMatchesScan(pyramid, *samples, first, last);
        }
        requireMatchesScan(pyramid, *samples, 0, kRandomSignalSize);
    }

    SECTION("The overview shares its source samples with preview")
    {
        const auto samples = makeSignal(kExhaustiveSizes.back(), rng);
        const ui::MinMaxPyramid pyramid(samples);
        CHECK(pyramid.samples() == samples);
    }
}
