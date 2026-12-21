// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <set>
#include <span>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "core/audio_buffer.h"
#include "core/error.h"
#include "detection/detector.h"
#include "dsp/cycle_similarity.h"
#include "selection/selector.h"
#include "selection/selector_preparation.h"
#include "selection/selector_strategies.h"

namespace core = david303ttl::wfcTTL::core;
namespace detection = david303ttl::wfcTTL::detection;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace selection = david303ttl::wfcTTL::selection;

namespace {
constexpr int kWaveformCount = 8;
constexpr int kWaveformSamples = 200;

constexpr int kSinePeriodSamples = 480;

using wfcttl::tests::makeSine;

std::vector<float> addNoise(const std::vector<float> &input, const float amount, const uint32_t seed)
{
    auto output = input;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> noise(-amount, amount);
    for (auto &sample : output)
    {
        sample += noise(rng);
    }
    return output;
}

using wfcttl::tests::makeMonoBuffer;

std::span<const float> waveform(const int index)
{
    static const auto waveforms = [] {
        std::vector<std::vector<float>> built;
        for (int harmonic = 2; harmonic < 2 + kWaveformCount; ++harmonic)
        {
            std::vector<float> samples(kWaveformSamples);
            for (int n = 0; n < kWaveformSamples; ++n)
            {
                const auto phase = core::constants::kTwoPi * static_cast<float>(n) / kWaveformSamples;
                samples[static_cast<size_t>(n)] = std::sin(phase) + std::sin(static_cast<float>(harmonic) * phase);
            }
            built.push_back(std::move(samples));
        }
        return built;
    }();
    return waveforms[static_cast<size_t>(index % kWaveformCount)];
}

std::vector<selection::Candidate> makeCandidates()
{
    std::vector<selection::Candidate> candidates{
        {7, 120.0f, 100.0f, 0.40f, 0.90f}, {3, 125.0f, 102.0f, 0.38f, 0.91f}, {4, 260.0f, 220.0f, 0.61f, 0.88f},
        {1, 500.0f, 440.0f, 0.75f, 0.85f}, {9, 515.0f, 441.0f, 0.74f, 0.87f}, {2, 900.0f, 880.0f, 0.90f, 0.82f},
        {8, 920.0f, 878.0f, 0.91f, 0.83f}, {5, 1500.0f, 1320.0f, 1.10f, 0.80f}};
    for (size_t index = 0; index < candidates.size(); ++index)
    {
        candidates[index].samples = waveform(static_cast<int>(index));
    }
    return candidates;
}

std::vector<selection::Candidate> makeRepeatedShapes(const int count, const int shapes)
{
    std::vector<selection::Candidate> candidates;
    for (int index = 0; index < count; ++index)
    {
        candidates.push_back({index, 100.0f + static_cast<float>(index), 100.0f, 0.1f, 0.9f, waveform(index % shapes)});
    }
    return candidates;
}

selection::Config makeThresholdConfig()
{
    selection::Config config;
    config.strategy = selection::Strategy::ThresholdUnique;
    config.targetCount = 4;
    config.numBins = 4;
    config.balanceBy = selection::BalanceAxis::SpectralCentroid;
    return config;
}

std::vector<selection::Candidate> adaptCandidates(const detection::DetectionResult &result,
                                                  const std::span<const float> mono)
{
    std::vector<selection::Candidate> candidates;
    candidates.reserve(result.featureMatrix.size());
    for (size_t index = 0; index < result.featureMatrix.size(); ++index)
    {
        const auto &feature = result.featureMatrix[index];
        const auto &cycle = result.cycles[index];
        candidates.push_back({cycle.index, feature.spectralCentroidHz, feature.estimatedF0Hz, 0.0f, cycle.confidence,
                              mono.subspan(static_cast<size_t>(cycle.startSample),
                                           static_cast<size_t>(cycle.endSample - cycle.startSample))});
    }
    return candidates;
}

}

TEST_CASE("Selection", "[selection][cancellation]")
{
    selection::Selector selector;
    const auto shapes60 = makeRepeatedShapes(60, kWaveformCount);
    const auto shapes40 = makeRepeatedShapes(40, 4);

    SECTION("Both strategies are deterministic per seed, vary with it and stop when cancelled")
    {
        for (const auto strategy : {selection::Strategy::ThresholdUnique, selection::Strategy::MaxMin})
        {
            auto config = makeThresholdConfig();
            config.strategy = strategy;
            config.targetCount = 6;

            int checks = 0;
            const auto cancelledAfterTwoChecks = selector.run(shapes60, config, [&checks]() { return ++checks > 2; });
            REQUIRE_FALSE(cancelledAfterTwoChecks);
            CHECK(cancelledAfterTwoChecks.error().code == core::ErrorCode::OperationCancelled);
            CHECK(checks == 3);

            const auto first = selector.run(shapes60, config, []() { return false; });
            const auto repeated = selector.run(shapes60, config);
            REQUIRE(first);
            REQUIRE(repeated);
            CHECK(first.value().selectedIndices == repeated.value().selectedIndices);
            CHECK(static_cast<int>(first.value().selectedIndices.size()) <= config.targetCount);
            CHECK(std::is_sorted(first.value().selectedIndices.begin(), first.value().selectedIndices.end()));
            ++config.seed;
            const auto reseeded = selector.run(shapes60, config);
            REQUIRE(reseeded);
            CHECK(first.value().selectedIndices != reseeded.value().selectedIndices);
        }

        auto config = makeThresholdConfig();
        config.targetCount = 6;
        auto preparedResult = selection::detail::prepareInputs(shapes60, config);
        REQUIRE(preparedResult);
        auto prepared = std::move(preparedResult.value());
        selection::detail::Picks *picksForCancellation = nullptr;
        selection::detail::Picks picks(prepared, [&picksForCancellation]() {
            return picksForCancellation != nullptr && picksForCancellation->size() >= 2U;
        });
        picksForCancellation = &picks;
        std::mt19937 rng(static_cast<uint32_t>(config.seed));
        selection::detail::selectThresholdUnique(picks, config, config.targetCount, rng);
        CHECK(picks.size() == 2U);
        CHECK(picks.cancelled());
    }

    SECTION("Picks exclude self-similarity and stay consistent after removal")
    {
        const auto shapes = makeCandidates();
        auto config = makeThresholdConfig();
        auto preparedResult = selection::detail::prepareInputs(shapes, config);
        REQUIRE(preparedResult);
        const auto prepared = std::move(preparedResult.value());
        REQUIRE(prepared.candidates.size() >= 3U);
        const auto similarity = [&prepared](const size_t lhs, const size_t rhs) {
            return dsp::cycleSimilarity(prepared.candidates[lhs].shape, prepared.candidates[rhs].shape);
        };

        selection::detail::Picks picks(prepared);
        picks.add(0U);
        CHECK(picks.nearest(0U) == 0.0f);
        CHECK(picks.closestPairSimilarity() == 0.0f);
        picks.add(1U);
        picks.add(2U);
        CHECK(picks.nearest(0U) == Approx(std::max(similarity(0U, 1U), similarity(0U, 2U))));

        const auto binOfRemoved = static_cast<size_t>(prepared.candidates[1U].binIndex);
        const auto binCountBefore = picks.perBin()[binOfRemoved];
        picks.remove(1U);
        CHECK_FALSE(picks.contains(1U));
        CHECK(picks.perBin()[binOfRemoved] == binCountBefore - 1);
        CHECK(picks.nearest(0U) == Approx(similarity(0U, 2U)));
        CHECK(picks.nearest(1U) == Approx(std::max(similarity(1U, 0U), similarity(1U, 2U))));
        CHECK(picks.closestPairSimilarity() == Approx(similarity(0U, 2U)));
    }

    SECTION("Inputs are normalized, prefiltered and validated before selection")
    {
        auto withNonFinite = makeCandidates();
        withNonFinite.push_back({11, std::numeric_limits<float>::quiet_NaN(), 220.0f, 0.1f, 0.7f, waveform(0)});
        withNonFinite.push_back({10, 120.0f, 120.0f, 0.2f, 0.7f, waveform(1)});
        auto config = makeThresholdConfig();
        config.targetCount = 3;
        config.numBins = 6;
        const auto normalized = selector.run(withNonFinite, config);
        REQUIRE(normalized);
        REQUIRE(normalized.value().selectedIndices.size() == 3);
        REQUIRE(std::find(normalized.value().selectedIndices.begin(), normalized.value().selectedIndices.end(), 11) ==
                normalized.value().selectedIndices.end());

        std::vector<selection::Candidate> degenerate(5, {0, 200.0f, 220.0f, 0.1f, 0.8f, waveform(0)});
        for (size_t index = 0; index < degenerate.size(); ++index)
        {
            degenerate[index].originalIndex = static_cast<int>(index);
        }
        const auto degenerateResult = selector.run(degenerate, config);
        REQUIRE(degenerateResult);
        REQUIRE(degenerateResult.value().selectedIndices.size() == 1);
        REQUIRE(degenerateResult.value().underfilledExportBlocked);

        auto filtered = makeCandidates();
        filtered.push_back({11, std::numeric_limits<float>::quiet_NaN(), 120.0f, 0.1f, 0.7f, waveform(0)});
        auto prefilter = makeThresholdConfig();
        prefilter.targetCount = 3;
        prefilter.prefilterRules.minConfidence = 0.86f;
        prefilter.prefilterRules.centroidRangeHz = {120.0f, 600.0f};
        prefilter.prefilterRules.f0RangeHz = {95.0f, 500.0f};
        const auto prefiltered = selector.run(filtered, prefilter);
        REQUIRE(prefiltered);
        REQUIRE_FALSE(prefiltered.value().selectedIndices.empty());
        for (const auto selectedId : prefiltered.value().selectedIndices)
        {
            const auto candidate = std::find_if(filtered.begin(), filtered.end(), [selectedId](const auto& value) {
                return value.originalIndex == selectedId;
            });
            REQUIRE(candidate != filtered.end());
            REQUIRE(std::isfinite(candidate->spectralCentroidHz));
            REQUIRE(candidate->confidence >= *prefilter.prefilterRules.minConfidence);
            REQUIRE(candidate->spectralCentroidHz >= prefilter.prefilterRules.centroidRangeHz->first);
            REQUIRE(candidate->spectralCentroidHz <= prefilter.prefilterRules.centroidRangeHz->second);
            REQUIRE(candidate->f0Hz >= prefilter.prefilterRules.f0RangeHz->first);
            REQUIRE(candidate->f0Hz <= prefilter.prefilterRules.f0RangeHz->second);
        }

        const auto plain = makeCandidates();
        auto invalid = makeThresholdConfig();
        for (const auto limit : {-0.1f, 1.1f, std::numeric_limits<float>::quiet_NaN()})
        {
            invalid.similarityLimit = limit;
            const auto rejected = selector.run(plain, invalid);
            REQUIRE_FALSE(rejected);
            REQUIRE(core::toString(rejected.error().code) == "INVALID_ARGUMENT");
            CHECK(std::string(rejected.error().message) == "Similarity limit must be between 0 and 1.");
        }
        invalid = makeThresholdConfig();
        invalid.prefilterRules.centroidRangeHz = std::pair{500.0f, 100.0f};
        const auto reversed = selector.run(plain, invalid);
        REQUIRE_FALSE(reversed);
        CHECK(std::string(reversed.error().message) == "Centroid range must be two nonnegative frequencies, low then high.");
    }

    SECTION("Threshold Unique and unbounded picks respect the similarity limit, targets and chain ceiling")
    {
        const auto uniqueConfig = makeThresholdConfig();
        const auto unique = selector.run(shapes40, uniqueConfig);
        REQUIRE(unique);
        REQUIRE(unique.value().selectedIndices.size() == 4);
        std::set<int> shapes;
        for (const auto index : unique.value().selectedIndices)
        {
            shapes.insert(index % 4);
        }
        REQUIRE(shapes.size() == 4);
        REQUIRE(unique.value().closestPairSimilarity < uniqueConfig.similarityLimit);

        auto config = makeThresholdConfig();
        config.similarityLimit = 1.0f;
        const auto repeated = selector.run(makeRepeatedShapes(8, 1), config);
        REQUIRE(repeated);
        REQUIRE(repeated.value().selectedIndices.size() == 4);

        config = makeThresholdConfig();
        config.targetCount = 6;
        const auto blocked = selector.run(shapes40, config);
        REQUIRE(blocked);
        REQUIRE(blocked.value().selectedIndices.size() == 4);
        REQUIRE(blocked.value().underfilledExportBlocked);

        config = makeThresholdConfig();
        config.chainMultiplier = 2;
        const auto multiChain = selector.run(makeRepeatedShapes(4, 4), config);
        REQUIRE(multiChain);
        REQUIRE(multiChain.value().underfilledExportBlocked);
        REQUIRE(multiChain.value().selectedIndices.size() <
                static_cast<size_t>(config.targetCount * config.chainMultiplier));

        auto phasePair = makeRepeatedShapes(2, 1);
        const auto source = waveform(0);
        std::vector<float> shifted(source.begin(), source.end());
        std::rotate(shifted.begin(), shifted.begin() + kWaveformSamples / 4, shifted.end());
        phasePair.back().samples = shifted;
        config = makeThresholdConfig();
        config.targetCount = 2;
        for (const auto limit : {0.0f, 0.01f})
        {
            config.similarityLimit = limit;
            const auto phase = selector.run(phasePair, config);
            REQUIRE(phase);
            CHECK(phase.value().selectedIndices.size() == 1);
            CHECK(phase.value().underfilledExportBlocked);
        }

        config = makeThresholdConfig();
        config.unbounded = true;
        config.targetCount = 4;
        config.chainMultiplier = 3;
        const auto admitted = selector.run(shapes40, config);
        REQUIRE(admitted);
        CHECK(admitted.value().selectedIndices.size() == 4);
        CHECK_FALSE(admitted.value().underfilledExportBlocked);
        CHECK(admitted.value().selectedIndices == selector.run(shapes40, config).value().selectedIndices);
        config.chainMultiplier = 1;
        config.targetCount = 2;
        const auto ceiling = selector.run(shapes40, config);
        REQUIRE(ceiling);
        CHECK(ceiling.value().selectedIndices.size() == 2);
        config.similarityLimit = 1.0f;
        config.targetCount = 4;
        config.chainMultiplier = 3;
        const auto everything = selector.run(shapes40, config);
        REQUIRE(everything);
        CHECK(everything.value().selectedIndices.size() == 12);
    }

    SECTION("MaxMin balances bins, and detection features feed selection")
    {
        auto six = makeCandidates();
        six.resize(6);
        selection::Config maxMin;
        maxMin.strategy = selection::Strategy::MaxMin;
        maxMin.targetCount = 4;
        maxMin.chainMultiplier = 2;
        maxMin.numBins = 4;
        maxMin.balanceBy = selection::BalanceAxis::SpectralCentroid;
        const auto balanced = selector.run(six, maxMin);
        REQUIRE(balanced);
        REQUIRE(balanced.value().selectedIndices.size() == six.size());
        REQUIRE(balanced.value().selectedIndices.size() <=
                static_cast<size_t>(maxMin.targetCount * maxMin.chainMultiplier));

        std::vector<selection::Candidate> clustered{
            {0, 10.0f, 100.0f, 0.2f, 0.9f},  {1, 11.0f, 101.0f, 0.2f, 0.9f},  {2, 12.0f, 102.0f, 0.2f, 0.9f},
            {3, 100.0f, 200.0f, 0.3f, 0.9f}, {4, 200.0f, 300.0f, 0.4f, 0.9f}, {5, 300.0f, 400.0f, 0.5f, 0.9f}};
        for (size_t index = 0; index < clustered.size(); ++index)
        {
            clustered[index].samples = waveform(static_cast<int>(index));
        }
        selection::Config reallocation;
        reallocation.strategy = selection::Strategy::MaxMin;
        reallocation.targetCount = 3;
        reallocation.numBins = 4;
        reallocation.balanceBy = selection::BalanceAxis::SpectralCentroid;
        const auto reallocated = selector.run(clustered, reallocation);
        REQUIRE(reallocated);
        const auto& reallocatedIds = reallocated.value().selectedIndices;
        REQUIRE(reallocatedIds.size() == static_cast<size_t>(reallocation.targetCount));
        REQUIRE(std::find(reallocatedIds.begin(), reallocatedIds.end(), 0) != reallocatedIds.end());
        REQUIRE(std::find(reallocatedIds.begin(), reallocatedIds.end(), 1) == reallocatedIds.end());
        REQUIRE(std::find(reallocatedIds.begin(), reallocatedIds.end(), 2) == reallocatedIds.end());
        REQUIRE(std::count_if(reallocatedIds.begin(), reallocatedIds.end(), [](const int index) {
                    return index >= 3 && index <= 5;
                }) == 2);
        auto expectedClosestPairSimilarity = 0.0f;
        for (size_t lhs = 0; lhs < reallocatedIds.size(); ++lhs)
        {
            for (size_t rhs = lhs + 1U; rhs < reallocatedIds.size(); ++rhs)
            {
                const auto lhsShape = dsp::makeCycleShape(clustered[static_cast<size_t>(reallocatedIds[lhs])].samples);
                const auto rhsShape = dsp::makeCycleShape(clustered[static_cast<size_t>(reallocatedIds[rhs])].samples);
                expectedClosestPairSimilarity =
                    std::max(expectedClosestPairSimilarity, dsp::cycleSimilarity(lhsShape, rhsShape));
            }
        }
        REQUIRE(reallocated.value().closestPairSimilarity == Approx(expectedClosestPairSimilarity));

        detection::Detector detector;
        detection::Config detectionConfig;
        detectionConfig.minCycleLength = 400;
        detectionConfig.maxCycleLength = 560;
        const auto input = makeMonoBuffer(addNoise(makeSine(kSinePeriodSamples, 28, 0.8f), 0.01f, 123));
        const auto detectionResult = detector.run(input, detection::Mode::Analysis, detectionConfig);
        REQUIRE(detectionResult);
        const auto mono = input.getMono();
        REQUIRE(mono);
        const auto detected = adaptCandidates(detectionResult.value(), mono.value());
        auto config = makeThresholdConfig();
        config.targetCount = 6;
        config.numBins = 6;
        const auto first = selector.run(detected, config);
        const auto second = selector.run(detected, config);
        REQUIRE(first);
        REQUIRE(second);
        REQUIRE(first.value().selectedIndices == second.value().selectedIndices);
        REQUIRE(first.value().selectedIndices.size() == 1);
        REQUIRE(first.value().underfilledExportBlocked);
    }
}
