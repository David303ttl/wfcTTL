// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <algorithm>
#include <limits>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "app/preset_manager.h"
#include "app/session_manager.h"
#include "core/app_version.h"
#include "core/audio_buffer.h"
#include "core/error.h"
#include "core/id_generator.h"
#include "core/json.h"
#include "core/numeric_utils.h"
#include "core/storage_utils.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/settings.h"

namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace app = david303ttl::wfcTTL::app;
namespace ui = david303ttl::wfcTTL::ui;

namespace core = david303ttl::wfcTTL::core;

TEST_CASE("Core value types", "[core]")
{
    auto buffer = core::AudioBuffer::create({-2.0f, -0.5f, 0.5f, 2.0f}, 48000, 1, 4);
    REQUIRE(buffer);
    REQUIRE(buffer.value().samples()[0] == Approx(-1.0f));
    REQUIRE(buffer.value().samples()[3] == Approx(1.0f));
    REQUIRE(buffer.value().durationSeconds() == Approx(4.0f / 48000.0f));
    REQUIRE(buffer.value().channel(0).size() == 4);

    SECTION("Buffer dimensions cannot wrap to an apparently matching sample count")
    {
        constexpr int dimension = 1 << 16;
        REQUIRE_FALSE(core::AudioBuffer::create({}, 48000, dimension, dimension));
    }

    SECTION("FFT size rejects powers outside the supported signed range")
    {
        constexpr size_t largest = size_t{1} << (std::numeric_limits<int>::digits - 1);
        REQUIRE(core::nextPowerOfTwo(largest) == static_cast<int>(largest));
        REQUIRE(core::nextPowerOfTwo(largest + 1) == 0);
        REQUIRE(core::nextPowerOfTwo(std::numeric_limits<size_t>::max()) == 0);
    }

    SECTION("A void result carries success or the original error")
    {
        const core::Result<void> success;
        REQUIRE(success);
        const core::Result<void> failure = core::makeError(core::ErrorCode::InvalidArgument);
        REQUIRE_FALSE(failure);
        REQUIRE(failure.error().code == core::ErrorCode::InvalidArgument);
    }

    SECTION("JSON writers own the schema version and reject non-finite numbers")
    {
        auto root = core::json::makeObject();
        core::json::set(root, core::json::kSchemaVersionKey, core::json::text("wrong"));
        REQUIRE(core::json::parseDocument(core::json::writeDocument(root)));
        REQUIRE(core::json::number(std::numeric_limits<float>::infinity()).isVoid());
        REQUIRE(core::json::number(std::numeric_limits<float>::quiet_NaN()).isVoid());
        REQUIRE(static_cast<double>(core::json::number(0.1f)) == 0.1);
    }

    auto badShape = core::AudioBuffer::create({0.0f, 1.0f}, 48000, 2, 2);
    REQUIRE_FALSE(badShape);
    REQUIRE(core::toString(badShape.error().code) == "INVALID_AUDIO");
    auto badSample =
        core::AudioBuffer::create({0.0f, std::numeric_limits<float>::quiet_NaN()}, 48000, 1, 2);
    REQUIRE_FALSE(badSample);
    REQUIRE(core::toString(badSample.error().code) == "INVALID_AUDIO");

    auto stereo = core::AudioBuffer::create({0.0f, 0.5f, 1.0f, 1.0f, 0.5f, 0.0f}, 48000, 2, 3);
    REQUIRE(stereo);
    auto mono = stereo.value().getMono();
    REQUIRE(mono);
    REQUIRE(mono.value() == std::vector<float>({0.5f, 0.5f, 0.5f}));

    auto tooShort = core::AudioBuffer::create(std::vector<float>(100, 0.1f), 48000, 1, 100);
    REQUIRE(tooShort);
    auto shortRms = tooShort.value().monoRms();
    REQUIRE_FALSE(shortRms);
    REQUIRE(core::toString(shortRms.error().code) == "AUDIO_TOO_SHORT");
    auto silent = core::AudioBuffer::create(std::vector<float>(12000, 0.0f), 48000, 1, 12000);
    REQUIRE(silent);
    auto silentRms = silent.value().monoRms();
    REQUIRE_FALSE(silentRms);
    REQUIRE(core::toString(silentRms.error().code) == "INPUT_TOO_SILENT");

    core::IdGenerator generator;

    generator.advanceTime(1000);
    const auto stateAfterFirst = generator.state();
    REQUIRE(stateAfterFirst.lastTimestampMs == 1000);
    REQUIRE(stateAfterFirst.logicalCounter == 0);

    generator.advanceTime(1000);
    const auto stateAfterSameMs = generator.state();
    REQUIRE(stateAfterSameMs.lastTimestampMs == 1000);
    REQUIRE(stateAfterSameMs.logicalCounter == 1);

    generator.advanceTime(995);
    const auto stateAfterRollback = generator.state();
    REQUIRE(stateAfterRollback.lastTimestampMs == 1000);
    REQUIRE(stateAfterRollback.logicalCounter == 2);

    const auto sessionId = generator.nextSessionId();
    const auto exportId = generator.nextExportId();
    REQUIRE(sessionId.rfind("sess_", 0) == 0);
    REQUIRE(exportId.rfind("exp_", 0) == 0);
    REQUIRE(sessionId != exportId);
}

namespace {

constexpr double kRecoveryRegionStartSeconds = 1.25;
constexpr double kRecoveryRegionEndSeconds = 4.75;
constexpr int kRecoveryPresetDurationSeconds = 60;
constexpr double kRecoveryViewportStartSeconds = 1.0;
constexpr double kRecoveryViewportEndSeconds = 5.0;
constexpr char kRecoveryCurrentTabDetect[] = "detect";
constexpr char kRecoveryTimestampUtc[] = "2026-03-20T10:00:00Z";
}

TEST_CASE("Session and preset managers", "[core][app][unicode]")
{
    SECTION("SessionManager keeps library groups and round-trips recovery snapshots under a non-ASCII root")
    {
        const auto root = wfcttl::tests::uniqueNonAsciiTempRoot("session");
        app::SessionManager sessions;
        const auto groupAResult = sessions.ensureLibraryGroupId(root);
        REQUIRE(groupAResult);
        const auto groupA = groupAResult.value();
        REQUIRE(core::storage::isSafeGeneratedId(groupA));
        REQUIRE(david303ttl::wfcTTL::pipeline::library::isValidGroupId(groupA));
        const auto sameGroup = sessions.ensureLibraryGroupId(root);
        REQUIRE(sameGroup);
        REQUIRE(sameGroup.value() == groupA);
        std::filesystem::create_directories(root / groupA);
        sessions.reset();
        const auto groupB = sessions.ensureLibraryGroupId(root);
        REQUIRE(groupB);
        REQUIRE(groupB.value() != groupA);

        const auto sourcePath = root / L"\u017ar\u00f3d\u0142o_\u65e5\u672c.wav";
        REQUIRE(sessions.beginRecoveryTracking(root));
        app::RecoverySnapshot snapshot;
        snapshot.activeSource = sourcePath;
        snapshot.workingRegion.regionStartSeconds = kRecoveryRegionStartSeconds;
        snapshot.workingRegion.regionEndSeconds = kRecoveryRegionEndSeconds;
        snapshot.workingRegion.regionEnabled = true;
        snapshot.workingRegion.usesPresetDuration = false;
        snapshot.workingRegion.presetDurationSeconds = kRecoveryPresetDurationSeconds;
        snapshot.workingRegion.viewportStartSeconds = kRecoveryViewportStartSeconds;
        snapshot.workingRegion.viewportEndSeconds = kRecoveryViewportEndSeconds;
        snapshot.currentTab = kRecoveryCurrentTabDetect;
        snapshot.timestampUtc = kRecoveryTimestampUtc;
        REQUIRE(sessions.persistRecoverySnapshot(snapshot));

        const auto json = wfcttl::tests::readTextFile(root / "session_recovery.json");
        for (const auto *member : {"\"working_region\"", "\"uses_preset_duration\"", "\"preset_duration_seconds\"",
                                   "\"viewport_start_seconds\"", "\"viewport_end_seconds\""})
        {
            REQUIRE(json.find(member) != std::string::npos);
        }

        app::SessionManager reader;
        REQUIRE(reader.beginRecoveryTracking(root));
        REQUIRE(reader.hasUncleanShutdown());
        REQUIRE(reader.latestRecoverySnapshot().has_value());
        const auto &loaded = reader.latestRecoverySnapshot().value();
        REQUIRE((loaded.activeSource == sourcePath));
        REQUIRE(loaded.workingRegion.regionStartSeconds == Approx(kRecoveryRegionStartSeconds));
        REQUIRE(loaded.workingRegion.regionEndSeconds == Approx(kRecoveryRegionEndSeconds));
        REQUIRE(loaded.workingRegion.regionEnabled);
        REQUIRE_FALSE(loaded.workingRegion.usesPresetDuration);
        REQUIRE(loaded.workingRegion.presetDurationSeconds == kRecoveryPresetDurationSeconds);
        REQUIRE(loaded.workingRegion.viewportStartSeconds == Approx(kRecoveryViewportStartSeconds));
        REQUIRE(loaded.workingRegion.viewportEndSeconds == Approx(kRecoveryViewportEndSeconds));

        const auto unsupportedRoot = wfcttl::tests::uniqueTempRoot("unsupported_recovery_schema");
        const auto recoveryPath = unsupportedRoot / "session_recovery.json";
        REQUIRE(core::storage::writeUtf8NoBom(recoveryPath,
                                              "{\n"
                                              "  \"schema_version\": \"unsupported\",\n"
                                              "  \"clean_shutdown\": false,\n"
                                              "  \"snapshot\": { \"active_source\": \"discarded.wav\" }\n"
                                              "}\n",
                                              core::ErrorCode::StorageCommitFailed));
        app::SessionManager unsupported;
        REQUIRE(unsupported.beginRecoveryTracking(unsupportedRoot));
        REQUIRE_FALSE(unsupported.hasUncleanShutdown());
        REQUIRE_FALSE(unsupported.latestRecoverySnapshot().has_value());
        REQUIRE(unsupported.recoveryDiagnostic().find(std::string(core::kAppVersion)) != std::string::npos);
        const auto rewritten = core::storage::readUtf8Text(recoveryPath, core::ErrorCode::StorageCommitFailed);
        REQUIRE(rewritten);
        REQUIRE(rewritten.value().find("\"schema_version\": \"" + std::string(core::kAppVersion) + "\"") !=
                std::string::npos);
    }

    SECTION("PresetManager lists starters, matches presets and saves, finds and deletes non-ASCII user presets")
    {
        const auto root = wfcttl::tests::uniqueNonAsciiTempRoot("presets");
        const app::PresetManager presets(root);
        std::vector<std::string> builtInNames;
        for (const auto &record : presets.listDetectionPresets())
        {
            REQUIRE(record.builtIn);
            builtInNames.push_back(record.name);
        }
        REQUIRE(builtInNames == std::vector<std::string>{"Analysis", "SCW Library", "All SCW", "Fast", "Relaxed"});

        const auto relaxed = presets.findDetectionPreset("builtin.relaxed").value();
        REQUIRE(app::PresetManager::matchesDetectionPreset(relaxed, relaxed.detection, relaxed.selection,
                                                           relaxed.exportSettings));
        auto otherRunSize = relaxed.selection;
        otherRunSize.targetCount += 1;
        REQUIRE(app::PresetManager::matchesDetectionPreset(relaxed, relaxed.detection, otherRunSize,
                                                           relaxed.exportSettings));
        auto otherRate = relaxed.exportSettings;
        otherRate.setSampleRate(david303ttl::wfcTTL::core::constants::kExportSampleRate44k1);
        REQUIRE(app::PresetManager::matchesDetectionPreset(relaxed, relaxed.detection, relaxed.selection, otherRate));
        auto changed = relaxed.detection;
        changed.minCycleLength += 1;
        REQUIRE_FALSE(app::PresetManager::matchesDetectionPreset(relaxed, changed, relaxed.selection,
                                                                 relaxed.exportSettings));

        const std::string displayName = "M\u00f3j preset \u03a9\u03bc\u03ad\u03b3\u03b1_\u65e5\u672c";
        const auto presetFile = root / (core::storage::pathFromUtf8(displayName).wstring() + L".json");
        REQUIRE(presets.saveDetectionPreset(displayName, ui::DetectionSettings::defaults(),
                                            ui::SelectionSettings::defaults(), ui::ExportSettings::defaults()));
        REQUIRE(std::filesystem::exists(presetFile));
        REQUIRE(core::storage::writeUtf8NoBom(root / "unsupported.json", "{ \"schema_version\": \"unsupported\" }\n",
                                              core::ErrorCode::StorageCommitFailed));
        REQUIRE(core::storage::writeUtf8NoBom(root / "missing.json", "{}\n", core::ErrorCode::StorageCommitFailed));
        const auto records = presets.listDetectionPresets();
        const auto expectedId = "user." + displayName;
        REQUIRE(std::any_of(records.begin(), records.end(),
                            [&expectedId](const auto &record) { return record.id == expectedId; }));
        REQUIRE_FALSE(std::any_of(records.begin(), records.end(), [](const auto &record) {
            return record.id == "user.unsupported" || record.id == "user.missing";
        }));

        const auto found = presets.findDetectionPreset(expectedId);
        REQUIRE(found.has_value());
        REQUIRE(found->id == expectedId);
        REQUIRE(found->name == displayName);
        REQUIRE_FALSE(found->builtIn);
        REQUIRE(presets.deleteDetectionPreset(expectedId));
        REQUIRE_FALSE(std::filesystem::exists(presetFile));
    }
}
