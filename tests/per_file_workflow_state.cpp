// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

#include "core/storage_utils.h"
#include "pipeline/settings.h"
#include "ui/workflow_import_types.h"
#include "ui/workflow_model.h"

namespace ui = david303ttl::wfcTTL::ui;
namespace pipeline = david303ttl::wfcTTL::pipeline;

namespace {

constexpr double kSampleRate44100 = 44100.0;
constexpr int kDefaultPresetDuration = 30;
constexpr int kPresetDuration60 = 60;
constexpr int64_t kMillisPerSecond = 1000;
constexpr int64_t kMillisPerMinute = 60 * kMillisPerSecond;
constexpr int64_t kMillisPerHour = 60 * kMillisPerMinute;
constexpr int64_t kMillisPerDay = 24 * kMillisPerHour;
constexpr int64_t kRecentUnavailableAgeMs = 1 * kMillisPerSecond * kMillisPerSecond;
constexpr int kSyntheticSourceLengthSamples = 441000;

ui::WorkingRegionSnapshot makeRegionSnapshot(
    double regionStart = 0.0,
    double regionEnd = 30.0,
    bool usesPreset = true,
    int presetDuration = kDefaultPresetDuration,
    double viewportStart = 0.0,
    double viewportEnd = 30.0)
{
    ui::WorkingRegionSnapshot snapshot;
    snapshot.regionStartSeconds = regionStart;
    snapshot.regionEndSeconds = regionEnd;
    snapshot.usesPresetDuration = usesPreset;
    snapshot.presetDurationSeconds = presetDuration;
    snapshot.viewportStartSeconds = viewportStart;
    snapshot.viewportEndSeconds = viewportEnd;
    return snapshot;
}

ui::PerFileWorkflowState makePerFileState(
    const std::string &path,
    const ui::WorkingRegionSnapshot &region,
    int64_t timestampMs = 0,
    bool available = true)
{
    ui::PerFileWorkflowState state;
    state.sourcePath = path;
    state.region = region;
    state.updatedAtEpochMs = timestampMs;
    state.available = available;
    return state;
}

int64_t nowEpochMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void importRestore(ui::WorkflowModel &model, const std::string &path,
                   const double sampleRate = kSampleRate44100)
{
    model.importSources({path});
    model.restoreCurrentFileState(sampleRate, kSyntheticSourceLengthSamples);
}

void importRestoreAndSave(ui::WorkflowModel &model, const std::string &path)
{
    importRestore(model, path);
    model.saveCurrentFileState(kSampleRate44100);
}

bool hasSourcePath(const std::vector<ui::PerFileWorkflowState> &states, const std::string &path)
{
    return std::any_of(states.begin(), states.end(),
                       [&path](const ui::PerFileWorkflowState &state) { return state.sourcePath == path; });
}

}

TEST_CASE("PerFileWorkflowState", "[ui][workflow][per-file-cache]")
{
    SECTION("Each file keeps its own saved region, which survives a restart and is recorded by exports")
    {
        constexpr int kRegionStartSample = 44100;
        constexpr int kRegionEndSample = 88200;
        const std::string fileA = "audio/fileA.wav";
        const std::string fileB = "audio/fileB.wav";
        const std::string savedFile = "audio/saved.wav";
        const auto regionA = makeRegionSnapshot(5.0, 35.0, false, kDefaultPresetDuration, 0.0, 60.0);
        const auto regionB = makeRegionSnapshot(10.0, 70.0, true, kPresetDuration60, 5.0, 75.0);
        const auto now = nowEpochMs();

        ui::WorkflowModel model;
        model.restorePerFileWorkflowStates({makePerFileState(fileA, regionA, now - 2000, true),
                                            makePerFileState(fileB, regionB, now - 1000, true)});
        REQUIRE(model.perFileWorkflowStates().size() == 2U);

        importRestore(model, fileA);
        const auto restoredA = model.currentFileWorkingRegionSnapshot();
        REQUIRE(restoredA.has_value());
        REQUIRE(restoredA->regionStartSeconds == Approx(regionA.regionStartSeconds));
        REQUIRE(restoredA->regionEndSeconds == Approx(regionA.regionEndSeconds));
        importRestore(model, fileB);
        const auto restoredB = model.currentFileWorkingRegionSnapshot();
        REQUIRE(restoredB.has_value());
        REQUIRE(restoredB->regionStartSeconds == Approx(regionB.regionStartSeconds));
        REQUIRE(restoredB->regionEndSeconds == Approx(regionB.regionEndSeconds));
        REQUIRE(restoredA->regionStartSeconds != restoredB->regionStartSeconds);
        importRestore(model, "audio/unknown.wav");
        REQUIRE_FALSE(model.currentFileWorkingRegionSnapshot().has_value());

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        importRestore(model, fileA);
        model.saveCurrentFileState(kSampleRate44100, false, kPresetDuration60);
        const auto &states = model.perFileWorkflowStates();
        const auto savedA = std::find_if(states.begin(), states.end(),
                                         [&fileA](const auto &state) { return state.sourcePath == fileA; });
        REQUIRE(savedA != states.end());
        REQUIRE(savedA->updatedAtEpochMs > now - 2000);
        REQUIRE(savedA->region.presetDurationSeconds == kPresetDuration60);

        importRestore(model, savedFile);
        static_cast<void>(
            model.setAnalysisRegion({kRegionStartSample, kRegionEndSample, true}, kSyntheticSourceLengthSamples));
        const auto live = model.workingRegionSnapshot(kSampleRate44100);
        REQUIRE(live.regionStartSeconds == Approx(1.0));
        REQUIRE(live.regionEndSeconds == Approx(2.0));
        REQUIRE(live.regionEnabled);
        REQUIRE(model.workingRegionSnapshot(0.0).regionEndSeconds == Approx(0.0));
        model.saveCurrentFileState(kSampleRate44100);
        static_cast<void>(
            model.setAnalysisRegion({0, kSyntheticSourceLengthSamples, false}, kSyntheticSourceLengthSamples));
        REQUIRE(model.workingRegionSnapshot(kSampleRate44100).regionEndSeconds == Approx(2.0));

        for (const auto enabled : {false, true})
        {
            static_cast<void>(
                model.setAnalysisRegion({kRegionStartSample, kRegionEndSample, enabled}, kSyntheticSourceLengthSamples));
            model.saveCurrentFileState(kSampleRate44100);
            static_cast<void>(model.setAnalysisRegion({0, kSyntheticSourceLengthSamples, !enabled},
                                                      kSyntheticSourceLengthSamples));
            model.restoreCurrentFileState(kSampleRate44100, kSyntheticSourceLengthSamples);
            const auto region = model.analysisRegion();
            REQUIRE(region.enabled == enabled);
            REQUIRE(region.startSample == kRegionStartSample);
            REQUIRE(region.endSample == kRegionEndSample);
        }

        const auto beforeRestart = model.currentFileWorkingRegionSnapshot();
        REQUIRE(beforeRestart.has_value());
        ui::WorkflowModel restarted;
        restarted.restorePerFileWorkflowStates(model.perFileWorkflowStates());
        REQUIRE(restarted.perFileWorkflowStates().size() == model.perFileWorkflowStates().size());
        importRestore(restarted, savedFile);
        const auto restoredAgain = restarted.currentFileWorkingRegionSnapshot();
        REQUIRE(restoredAgain.has_value());
        REQUIRE(restoredAgain->regionStartSeconds == Approx(beforeRestart->regionStartSeconds));
        REQUIRE(restoredAgain->regionEndSeconds == Approx(beforeRestart->regionEndSeconds));
        REQUIRE(restoredAgain->regionEnabled == beforeRestart->regionEnabled);
        REQUIRE(restoredAgain->usesPresetDuration == beforeRestart->usesPresetDuration);
        REQUIRE(restoredAgain->viewportStartSeconds == Approx(beforeRestart->viewportStartSeconds));
        REQUIRE(restoredAgain->viewportEndSeconds == Approx(beforeRestart->viewportEndSeconds));
    }

    SECTION("The cache drops stale and unavailable entries first, then the least recent, and stays at capacity")
    {
        const size_t maxEntries = pipeline::kMaxPerFileWorkflowStates;
        constexpr size_t kUnavailableCount = 3;
        constexpr size_t kExtraImports = 8;
        const int64_t baseTime = nowEpochMs();

        ui::WorkflowModel model;
        std::vector<ui::PerFileWorkflowState> states;
        for (size_t i = 0; i < maxEntries - 1; ++i)
        {
            states.push_back(makePerFileState("audio/available" + std::to_string(i) + ".wav",
                                              makeRegionSnapshot(static_cast<double>(i), static_cast<double>(i + 30)),
                                              baseTime + static_cast<int64_t>(i) * 1000, true));
        }
        for (size_t i = 0; i < kUnavailableCount; ++i)
        {
            states.push_back(makePerFileState("audio/unavailable" + std::to_string(i) + ".wav",
                                              makeRegionSnapshot(static_cast<double>(i + 100),
                                                                 static_cast<double>(i + 130)),
                                              baseTime + static_cast<int64_t>(i) * 1000, false));
        }
        model.restorePerFileWorkflowStates(states);
        REQUIRE(model.perFileWorkflowStates().size() == maxEntries + 2);

        importRestoreAndSave(model, "audio/new_file.wav");
        REQUIRE(model.perFileWorkflowStates().size() == maxEntries);
        for (const auto &state : model.perFileWorkflowStates())
        {
            REQUIRE(david303ttl::wfcTTL::core::storage::pathToUtf8(state.sourcePath).find("unavailable") ==
                    std::string::npos);
        }

        for (size_t i = 0; i < kExtraImports; ++i)
        {
            importRestoreAndSave(model, "audio/new" + std::to_string(i) + ".wav");
        }
        const auto &cached = model.perFileWorkflowStates();
        REQUIRE(cached.size() == maxEntries);
        REQUIRE_FALSE(hasSourcePath(cached, "audio/available0.wav"));
        REQUIRE(hasSourcePath(cached, "audio/new" + std::to_string(kExtraImports - 1) + ".wav"));

        const int64_t staleThreshold =
            baseTime - (static_cast<int64_t>(pipeline::kStaleEntryRetentionDays) * kMillisPerDay);
        const std::string stalePath = "audio/stale_unavailable.wav";
        const std::string recentPath = "audio/recent_unavailable.wav";
        ui::WorkflowModel small;
        small.restorePerFileWorkflowStates(
            {makePerFileState(stalePath, makeRegionSnapshot(), staleThreshold - kRecentUnavailableAgeMs, false),
             makePerFileState(recentPath, makeRegionSnapshot(10.0, 40.0), baseTime - kRecentUnavailableAgeMs,
                              false)});
        importRestoreAndSave(small, "audio/new_file.wav");
        REQUIRE_FALSE(hasSourcePath(small.perFileWorkflowStates(), stalePath));
        REQUIRE(hasSourcePath(small.perFileWorkflowStates(), recentPath));
        REQUIRE(hasSourcePath(small.perFileWorkflowStates(), "audio/new_file.wav"));
    }
}
