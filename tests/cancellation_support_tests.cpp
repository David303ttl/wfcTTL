// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <chrono>
#include <filesystem>
#include <thread>
#include <vector>

#include "export/packager.h"
#include "pipeline/library_index.h"
#include "test_utils.h"

namespace david303ttl::wfcTTL::test {

using namespace pipeline;
using namespace exporting;

namespace {
constexpr int kCancellationTimeoutMillis = 5000;

using wfcttl::tests::uniqueTempRoot;

constexpr int kTestCycleSampleCount = 2304;
constexpr float kTestEvenSampleValue = 0.2f;
constexpr float kTestOddSampleValue = -0.2f;

[[nodiscard]] PackagingConfig makeTestConfig(const std::filesystem::path &root,
                                             const std::string &exportId,
                                             const int targetCount,
                                             const int chainMultiplier)
{
    PackagingConfig config;
    config.outputRoot = root;
    config.exportId = exportId;
    config.targetCount = targetCount;
    config.chainMultiplier = chainMultiplier;
    config.frameLength = core::constants::kDigitaktFrameLenC3;
    return config;
}

[[nodiscard]] std::vector<CycleInput> makeTestCycles(const int count)
{
    std::vector<CycleInput> cycles;
    cycles.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        CycleInput cycle;
        cycle.cycleId = i + 1;
        cycle.sourceStartSample = 0;
        cycle.sourceEndSample = kTestCycleSampleCount;
        cycle.sourceFile = "test.wav";
        cycle.samples.resize(kTestCycleSampleCount);
        for (size_t sampleIndex = 0; sampleIndex < cycle.samples.size(); ++sampleIndex)
        {
            cycle.samples[sampleIndex] = (sampleIndex % 2U == 0U) ? kTestEvenSampleValue : kTestOddSampleValue;
        }
        cycles.push_back(std::move(cycle));
    }
    return cycles;
}

}

TEST_CASE("Cancellation token and packager cancellation", "[cancellation]")
{
    CancellationToken token;
    REQUIRE_FALSE(token.isCancelled());
    token.cancel();
    REQUIRE(token.isCancelled());
    token.reset();
    REQUIRE_FALSE(token.isCancelled());

    std::thread canceler([&token]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        token.cancel();
    });
    bool cancelled = false;
    for (int i = 0; i < 100; ++i)
    {
        if (token.isCancelled())
        {
            cancelled = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    canceler.join();
    REQUIRE(cancelled);
    REQUIRE(token.isCancelled());

    for (int i = 0; i < 10; ++i)
    {
        token.reset();
        REQUIRE_FALSE(token.isCancelled());
        token.cancel();
        REQUIRE(token.isCancelled());
    }

    using namespace std::chrono;

    const auto testDir = uniqueTempRoot("wfc_cancel_before_start");
    REQUIRE(token.isCancelled());
    exporting::Packager packager;

    const auto config = makeTestConfig(testDir, "cleanup_export", 8, 1);
    const auto startTime = steady_clock::now();
    const auto result = packager.run(makeTestCycles(config.targetCount), config, token);
    const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - startTime).count();

    REQUIRE_FALSE(result);
    REQUIRE(result.error().code == core::ErrorCode::OperationCancelled);
    REQUIRE(elapsed < kCancellationTimeoutMillis);
    REQUIRE_FALSE(std::filesystem::exists(testDir / ".wfc_staging"));
    REQUIRE_FALSE(std::filesystem::exists(testDir / "cleanup_export"));
}

}
