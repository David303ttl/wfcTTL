// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include "core/app_version.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "io/audio_file_loader.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library/collections.h"
#include <algorithm>
#include "pipeline/library/library_writer.h"
#include "pipeline/library_index.h"

namespace core = david303ttl::wfcTTL::core;
namespace io = david303ttl::wfcTTL::io;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace library = david303ttl::wfcTTL::pipeline::library;

namespace {

constexpr int kSourceRate = 48000;
constexpr char kGroupA[] = "0123456789";
constexpr char kGroupB[] = "abcdef0123";

[[nodiscard]] std::vector<float> rampSamples(const size_t count, const float scale)
{
    std::vector<float> samples(count);
    for (size_t index = 0; index < count; ++index)
    {
        samples[index] = scale * std::sin(static_cast<float>(index) * 0.37f);
    }
    return samples;
}

[[nodiscard]] library::CycleToSave makeCycle(const int id, const std::int64_t start, const std::int64_t end)
{
    library::CycleToSave cycle;
    cycle.cycleId = id;
    cycle.sourceStartSample = start;
    cycle.sourceEndSample = end;
    cycle.spectralCentroidHz = 1000.0f + static_cast<float>(id);
    cycle.f0Hz = 110.0f;
    cycle.rms = 0.25f;
    cycle.samples = rampSamples(static_cast<size_t>(end - start), 0.5f + 0.01f * static_cast<float>(id));
    return cycle;
}

[[nodiscard]] library::SaveCyclesRequest makeRequest(const std::filesystem::path &root, const std::string &groupId,
                                                     std::vector<library::CycleToSave> cycles)
{
    library::SaveCyclesRequest request;
    request.libraryRoot = root;
    request.groupId = groupId;
    request.sourceFile = "audio/source.wav";
    request.sampleRate = kSourceRate;
    request.cycles = std::move(cycles);
    return request;
}

}

TEST_CASE("Library storage", "[library][unit][collections]")
{
    library::CycleTable table;
    table.collectionName = "Bright leads";
    table.rows.push_back({1, 100, 612, 1234.5f, 110.25f, 0.125f, {}, {}, "audio/\"quoted\" source.wav", kSourceRate});
    table.rows.push_back({4, 700, 1211, 987.0f, 220.0f, 0.5f, "Bright", {"lead", "keep"}, "bass.wav", 44100});

    const auto json = library::serializeCycleTable(table);

    const auto parsed = library::parseCycleTable(json);
    REQUIRE(parsed);
    REQUIRE(parsed.value().collectionName == table.collectionName);
    REQUIRE(parsed.value().rows.at(0).sourceFile == table.rows.front().sourceFile);
    REQUIRE(parsed.value().rows.at(1).sampleRate == 44100);
    REQUIRE(parsed.value().rows.size() == 2U);
    const auto &row = parsed.value().rows[1];
    REQUIRE(row.id == 4);
    REQUIRE(row.sourceStartSample == 700);
    REQUIRE(row.sourceEndSample == 1211);
    REQUIRE(row.spectralCentroidHz == Approx(987.0f));
    REQUIRE(row.name == "Bright");
    REQUIRE(row.tags == std::vector<std::string>{"lead", "keep"});
    REQUIRE(parsed.value().rows[0].name.empty());
    REQUIRE(parsed.value().rows[0].tags.empty());

    const auto unsupported = library::parseCycleTable(
        R"({ "schema_version": "0.0.1", "collection_name": "Test", "cycles": [] })");
    REQUIRE_FALSE(unsupported);
    REQUIRE(unsupported.error().code == core::ErrorCode::UnsupportedFormat);
    REQUIRE(std::string(unsupported.error().message).find(core::kAppVersion) != std::string::npos);

    const auto header = std::string(R"({ "schema_version": ")") + core::kAppVersion +
                        R"(", "collection_name": "Test", "cycles": [)";
    const auto duplicateIds = library::parseCycleTable(
        header + R"({ "id": 1, "source_file": "test.wav", "sample_rate": 48000, "source_start": 0, "source_end": 10, "centroid": 1, "f0": 1, "rms": 1, "name": "", "tags": [] },
                { "id": 1, "source_file": "test.wav", "sample_rate": 48000, "source_start": 10, "source_end": 20, "centroid": 1, "f0": 1, "rms": 1, "name": "", "tags": [] }] })");
    REQUIRE_FALSE(duplicateIds);
    const auto emptySpan = library::parseCycleTable(
        header + R"({ "id": 1, "source_file": "test.wav", "sample_rate": 48000, "source_start": 10, "source_end": 10, "centroid": 1, "f0": 1, "rms": 1, "name": "", "tags": [] }] })");
    REQUIRE_FALSE(emptySpan);

    REQUIRE(library::cycleKey(kGroupA, 12) == "0123456789/12");
    const auto parts = library::parseCycleKey("0123456789/12");
    REQUIRE(parts.has_value());
    REQUIRE(parts->groupId == kGroupA);
    REQUIRE(parts->cycleId == 12);
    REQUIRE_FALSE(library::parseCycleKey("Cycle 12").has_value());
    REQUIRE_FALSE(library::parseCycleKey("0123456789/0").has_value());
    REQUIRE_FALSE(library::parseCycleKey("../x/1").has_value());
    REQUIRE(library::cycleWavFileName(12) == std::filesystem::path("cycle_000012.wav"));

    const auto libraryRoot = wfcttl::tests::uniqueTempRoot("library_storage");
    pipeline::CancellationToken token;

    const auto saveRoot = libraryRoot / "save";

    const auto firstSave = library::saveCycles(makeRequest(saveRoot, kGroupA, {makeCycle(1, 0, 400), makeCycle(2, 400, 800)}),
                                           token);
    REQUIRE(firstSave);
    REQUIRE(firstSave.value().savedCount == 2);
    REQUIRE(std::filesystem::exists(saveRoot / kGroupA / "cycles.json"));

    SECTION("Failed cycle batches leave the prior table and audio intact")
    {
        const auto transactionRoot = libraryRoot / "transaction";
        REQUIRE(library::saveCycles(makeRequest(transactionRoot, kGroupA, {makeCycle(1, 0, 400)}), token));
        const auto orphanPath = transactionRoot / kGroupA / "cycle_000003.wav";
        std::ofstream(orphanPath, std::ios::binary).put('x');

        const auto failed = library::saveCycles(
            makeRequest(transactionRoot, kGroupA, {makeCycle(2, 400, 800), makeCycle(3, 800, 1200)}), token);
        REQUIRE_FALSE(failed);
        REQUIRE(failed.error().code == core::ErrorCode::StorageCommitFailed);
        REQUIRE_FALSE(std::filesystem::exists(transactionRoot / kGroupA / "cycle_000002.wav"));
        REQUIRE(std::filesystem::exists(orphanPath));
        const auto unchanged = library::readCycleTable(transactionRoot / kGroupA);
        REQUIRE(unchanged);
        REQUIRE(unchanged.value().rows.size() == 1U);
        REQUIRE_FALSE(std::filesystem::exists(transactionRoot / kGroupA / ".wfc_save_staging"));
    }

    SECTION("Non-finite samples are rejected before creating a WAV")
    {
        const auto invalidPath = libraryRoot / "non_finite.wav";
        const std::vector<float> invalidSamples{0.25f, std::numeric_limits<float>::quiet_NaN()};
        REQUIRE_FALSE(library::writeFloatWav(invalidPath, invalidSamples, kSourceRate));
        REQUIRE_FALSE(std::filesystem::exists(invalidPath));
    }

    SECTION("Group ID generation reports filesystem inspection errors")
    {
        const auto blockedRoot = libraryRoot / "not_a_directory";
        std::ofstream(blockedRoot).put('x');
        const auto generatedId = library::makeGroupId(blockedRoot);
        REQUIRE_FALSE(generatedId);
        REQUIRE(generatedId.error().code == core::ErrorCode::StorageCommitFailed);
    }

    io::AudioFileLoader loader;
    const auto decoded = loader.load(saveRoot / kGroupA / "cycle_000002.wav", io::DecodePolicy::libraryCapped());
    REQUIRE(decoded);
    REQUIRE(decoded.value().sampleRate() == kSourceRate);
    const auto mono = decoded.value().getMono();
    REQUIRE(mono);
    const auto expected = makeCycle(2, 400, 800).samples;
    REQUIRE(mono.value().size() == expected.size());
    for (size_t index = 0; index < expected.size(); ++index)
    {
        REQUIRE(mono.value()[index] == expected[index]);
    }

    const auto before = std::filesystem::last_write_time(saveRoot / kGroupA / "cycles.json");
    const auto repeat = library::saveCycles(makeRequest(saveRoot, kGroupA, {makeCycle(1, 0, 400)}), token);
    REQUIRE(repeat);
    REQUIRE(repeat.value().savedCount == 0);
    REQUIRE(repeat.value().unchangedCount == 1);
    REQUIRE(std::filesystem::last_write_time(saveRoot / kGroupA / "cycles.json") == before);

    const auto corrected = library::saveCycles(makeRequest(saveRoot, kGroupA, {makeCycle(1, 0, 390)}), token);
    REQUIRE(corrected);
    REQUIRE(corrected.value().savedCount == 1);
    REQUIRE(corrected.value().table.rows.size() == 3U);
    REQUIRE(corrected.value().table.rows.back().id == 3);
    REQUIRE(corrected.value().table.rows.back().sourceEndSample == 390);

    const auto firstCycleAudio = loader.load(saveRoot / kGroupA / "cycle_000001.wav", io::DecodePolicy::libraryCapped());
    REQUIRE(firstCycleAudio);
    REQUIRE(firstCycleAudio.value().getMono().value().size() == 400U);

    const auto indexRoot = libraryRoot / "index";
    REQUIRE(library::saveCycles(makeRequest(indexRoot, kGroupA, {makeCycle(1, 0, 400), makeCycle(2, 400, 800)}), token));
    REQUIRE(library::saveCycles(makeRequest(indexRoot, kGroupB, {makeCycle(1, 0, 300)}), token));

    REQUIRE(library::writeFloatWav(indexRoot / kGroupB / "cycle_000002.wav", rampSamples(10, 0.1f), kSourceRate));
    std::filesystem::remove(indexRoot / kGroupA / "cycle_000002.wav");
    std::filesystem::create_directories(indexRoot / "fffffffff0");
    REQUIRE(core::storage::writeUtf8NoBom(indexRoot / "fffffffff0" / "cycles.json",
                                          R"({ "schema_version": "0.0.1", "cycles": [] })",
                                          core::ErrorCode::StorageCommitFailed));

    const auto index = pipeline::LibraryIndexer{}.refresh(indexRoot);
    REQUIRE(index);
    REQUIRE(index.value().entries.size() == 3U);
    REQUIRE(index.value().warnings.size() == 1U);
    REQUIRE(index.value().warnings.front().find("fffffffff0") != std::string::npos);
    REQUIRE(index.value().entries[0].stableCycleKey == "0123456789/1");
    REQUIRE(index.value().entries[2].stableCycleKey == "abcdef0123/1");
    REQUIRE(pipeline::findLibraryEntry(index.value(), "abcdef0123/2") == nullptr);
    REQUIRE(pipeline::findLibraryEntry(index.value(), "0123456789/2") != nullptr);

    const auto next = library::saveCycles(makeRequest(indexRoot, kGroupB, {makeCycle(5, 300, 700)}), token);
    REQUIRE(next);
    REQUIRE(next.value().table.rows.back().id == 5);

    const auto empty = pipeline::LibraryIndexer{}.refresh(indexRoot / "absent");
    REQUIRE(empty);
    REQUIRE(empty.value().entries.empty());

    const auto moveRoot = libraryRoot / "move";
    const auto originalFolder = moveRoot / "original";
    const auto movedFolder = moveRoot / "moved";
    REQUIRE(library::saveCycles(makeRequest(originalFolder, kGroupA, {makeCycle(1, 0, 400), makeCycle(2, 400, 800)}), token));

    auto movedIndex = pipeline::LibraryIndexer{}.refresh(originalFolder);
    REQUIRE(movedIndex);
    const auto updated = library::updateCycleMetadata(originalFolder, kGroupA,
                                                      pipeline::cycleTableForGroup(movedIndex.value(), kGroupA), 2,
                                                      "Warm pad", {"pad", "warm"});
    REQUIRE(updated);
    pipeline::applyCycleTable(movedIndex.value(), kGroupA, updated.value());
    REQUIRE(pipeline::findLibraryEntry(movedIndex.value(), "0123456789/2")->displayName == "Warm pad");

    REQUIRE_FALSE(core::storage::renameWithRetry(originalFolder, movedFolder));
    const auto reopenedMoved = pipeline::LibraryIndexer{}.refresh(movedFolder);
    REQUIRE(reopenedMoved);
    const auto *entry = pipeline::findLibraryEntry(reopenedMoved.value(), "0123456789/2");
    REQUIRE(entry != nullptr);
    REQUIRE(entry->displayName == "Warm pad");
    REQUIRE(entry->tags == std::vector<std::string>{"pad", "warm"});
    REQUIRE(entry->wavPath == movedFolder / kGroupA / "cycle_000002.wav");
    REQUIRE(std::filesystem::exists(entry->wavPath));

    const auto collectionRoot = libraryRoot / "collections";
    auto firstRequest = makeRequest(collectionRoot, kGroupA, {makeCycle(1, 0, 256)});
    firstRequest.collectionName = "First";
    auto secondRequest = makeRequest(collectionRoot, kGroupB, {makeCycle(1, 0, 256), makeCycle(2, 256, 512)});
    secondRequest.collectionName = "Second";
    secondRequest.sourceFile = "audio/other.wav";
    secondRequest.sampleRate = 44100;
    auto &duplicate = secondRequest.cycles.front().samples;
    std::rotate(duplicate.begin(), duplicate.begin() + 64, duplicate.end());
    for (auto &sample : duplicate)
        sample *= 0.25f;
    auto &different = secondRequest.cycles.back().samples;
    for (size_t i = 0; i < different.size(); ++i)
        different[i] = std::sin(static_cast<float>(i) * 0.024543693f);
    REQUIRE(library::saveCycles(firstRequest, token));
    REQUIRE(library::saveCycles(secondRequest, token));
    const auto scanned = pipeline::LibraryIndexer{}.refresh(collectionRoot);
    REQUIRE(scanned);
    const auto &entries = scanned.value().entries;
    REQUIRE(entries.size() == 3);
    const auto matches = library::classifyCollections(entries, 0.9f, {});
    REQUIRE(matches.unreadable == 0);
    REQUIRE(matches.unique.size() == 2);
    REQUIRE(matches.rejected.contains(entries[1].stableCycleKey));
    REQUIRE(library::classifyCollections(entries, 1.0f, {}).unique.size() == 3);
    const std::vector<pipeline::LibraryIndexEntry> selected{entries.front(), entries.back()};
    const auto id = library::makeGroupId(collectionRoot);
    REQUIRE(id);
    const auto saved = library::saveCollection(collectionRoot, id.value(), "Curated", selected, token);
    REQUIRE(saved);
    const auto reopenedCollections = pipeline::LibraryIndexer{}.refresh(collectionRoot);
    REQUIRE(reopenedCollections);
    REQUIRE(reopenedCollections.value().entries.size() == 5);
    for (size_t i = 0; i < selected.size(); ++i)
    {
        const auto *copy = pipeline::findLibraryEntry(reopenedCollections.value(),
                                                      library::cycleKey(id.value(), static_cast<int>(i + 1)));
        REQUIRE(copy);
        CHECK(copy->collectionName == "Curated");
        CHECK(copy->sampleRate == selected[i].sampleRate);
        CHECK(copy->sourceFile == selected[i].sourceFile);
        CHECK(copy->wavPath != selected[i].wavPath);
        const auto audio = io::AudioFileLoader{}.load(copy->wavPath, io::DecodePolicy::libraryCapped());
        REQUIRE(audio);
        CHECK(audio.value().sampleRate() == selected[i].sampleRate);
    }
    const auto cancelledId = library::makeGroupId(collectionRoot);
    REQUIRE(cancelledId);
    token.cancel();
    CHECK_FALSE(library::saveCollection(collectionRoot, cancelledId.value(), "Aborted", selected, token));
    CHECK_FALSE(std::filesystem::exists(collectionRoot / cancelledId.value()));
}
