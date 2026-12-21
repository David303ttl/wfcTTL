// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <filesystem>
#include <numeric>
#include <sstream>
#include <unordered_map>

#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "test_utils.h"
#include "ui/helpers/path_helpers.h"
#include "ui/workflow_model.h"

namespace core = david303ttl::wfcTTL::core;
namespace ui = david303ttl::wfcTTL::ui;
namespace {
constexpr int kDetectedCyclesForUiTests = 16;
constexpr int kSortFeatureLowCycleId = 1;
constexpr int kSortFeatureHighCycleId = 16;
constexpr float kSortFeatureCentroidLow = -1.0f;
constexpr float kSortFeatureCentroidHigh = 0.5f;
constexpr float kSortFeatureF0Low = 10.0f;
constexpr float kSortFeatureF0High = 20.0f;
constexpr float kSortFeatureRmsLow = 0.2f;
constexpr float kSortFeatureRmsHigh = 0.3f;
constexpr int kExpandedTargetCount = 16;
constexpr int kUnderfillTargetCount = 64;
constexpr int kDetectedCyclesForChainSets = 200;
constexpr int kRegionSampleCount = 1000;
constexpr int kRegionStartSample = 100;
constexpr int kRegionEndSample = 700;
constexpr int kCandidateStrideSamples = 100;
constexpr int kCandidateLengthSamples = 80;
constexpr int kManualIndependentCycleCount = 4;

[[nodiscard]] std::string cycleLabel(const int cycleId)
{
    std::ostringstream stream;
    stream << "Cycle " << cycleId;
    return stream.str();
}

[[nodiscard]] ui::DetectionCandidateSet candidateSetForCount(const int count)
{
    ui::DetectionCandidateSet result;
    result.sourceLengthSamples = count * kCandidateStrideSamples;
    result.candidates.reserve(static_cast<size_t>(count));
    for (int index = 0; index < count; ++index)
    {
        const auto start = index * kCandidateStrideSamples;
        result.candidates.push_back(
            {cycleLabel(index + 1), start, start + kCandidateLengthSamples});
    }
    return result;
}

void commitDetectedCycles(ui::WorkflowModel &workflow, ui::DetectionCandidateSet candidates)
{
    workflow.importSources({"audio/source.wav"});
    REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
    workflow.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt, std::move(candidates));
}
}

TEST_CASE("Workflow chain, export and cycle corrections", "[ui][chain][workflow][tabs][export][multiplier][boundaries][manual]")
{
    ui::WorkflowModel workflow;

    SECTION("Chain editing, undo redo, export gating, and cancel rollback follow the chain-builder contract")
    {
        commitDetectedCycles(workflow, candidateSetForCount(kDetectedCyclesForUiTests));

        REQUIRE(workflow.chainCycleIds().empty());
        for (int id = 1; id <= workflow.selectionSettings().targetCount; ++id)
        {
            REQUIRE(workflow.addCycleToChain(cycleLabel(id)));
        }
        auto selectionSettings = workflow.selectionSettings();
        selectionSettings.targetCount = kExpandedTargetCount;
        REQUIRE(workflow.setSelectionSettings(selectionSettings));
        REQUIRE(workflow.chainDirty());
        auto exportSettings = workflow.exportSettings();
        exportSettings.frameLength = wfcttl::tests::kDigitaktFrameLenC2;
        REQUIRE(workflow.setExportSettings(exportSettings));
        REQUIRE(workflow.exportSettings().frameLength == wfcttl::tests::kDigitaktFrameLenC2);
        REQUIRE(workflow.exportReadinessMessage().find("Chain has") != std::string::npos);
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Export));

        for (int cycleId = 9; cycleId <= 16; ++cycleId)
        {
            REQUIRE(workflow.addCycleToChain(cycleLabel(cycleId)));
        }
        REQUIRE(workflow.chainCycleIds().size() == static_cast<size_t>(kExpandedTargetCount));
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Export));

        REQUIRE(workflow.sortChain(ui::ChainSortMode::CycleIdDescending));
        REQUIRE(workflow.chainCycleIds().front() == cycleLabel(kSortFeatureHighCycleId));
        REQUIRE(workflow.chainCycleIds().back() == cycleLabel(kSortFeatureLowCycleId));

        std::unordered_map<std::string, ui::ChainCycleSortFeatures> sortFeatures;
        sortFeatures[cycleLabel(kSortFeatureHighCycleId)] =
            ui::ChainCycleSortFeatures{kSortFeatureCentroidLow, kSortFeatureF0Low, kSortFeatureRmsLow};
        sortFeatures[cycleLabel(kSortFeatureLowCycleId)] =
            ui::ChainCycleSortFeatures{kSortFeatureCentroidHigh, kSortFeatureF0High, kSortFeatureRmsHigh};
        REQUIRE(workflow.sortChain(ui::ChainSortMode::CentroidAscending, sortFeatures));
        REQUIRE(workflow.chainCycleIds().front() == cycleLabel(kSortFeatureHighCycleId));
        REQUIRE(workflow.chainCycleIds()[1] == cycleLabel(kSortFeatureLowCycleId));
        const auto beforeUnsupportedSort = workflow.chainCycleIds();
        REQUIRE_FALSE(workflow.sortChain(ui::ChainSortMode::SourceAscending, sortFeatures));
        REQUIRE(workflow.chainCycleIds() == beforeUnsupportedSort);

        const auto beforeInvalidDelete = workflow.chainCycleIds();
        const auto couldUndoBeforeInvalidDelete = workflow.isActionEnabled(ui::ShortcutAction::Undo);
        REQUIRE_FALSE(workflow.deleteChainIndex(workflow.chainCycleIds().size()));
        REQUIRE(workflow.chainCycleIds() == beforeInvalidDelete);
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Undo) == couldUndoBeforeInvalidDelete);

        const auto beforeSwapFront = workflow.chainCycleIds().front();
        REQUIRE(workflow.swapChainIndices(0, workflow.chainCycleIds().size() - 1));
        REQUIRE(workflow.chainCycleIds().front() != beforeSwapFront);
        REQUIRE(workflow.undo());
        REQUIRE(workflow.chainCycleIds().front() == beforeSwapFront);
        REQUIRE(workflow.redo());
        REQUIRE(workflow.chainCycleIds().front() != beforeSwapFront);

        const auto chainBeforeRun = workflow.chainCycleIds();
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Export));
        workflow.requestCancel();
        workflow.finishCancel();
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(workflow.chainCycleIds() == chainBeforeRun);
    }

    SECTION("Chain export tab eligibility allows library-first workflow via chain content")
    {
        commitDetectedCycles(workflow, candidateSetForCount(kDetectedCyclesForUiTests));
        REQUIRE(workflow.canEnterTab(ui::WorkflowTab::ChainExport));

        while (!workflow.chainCycleIds().empty())
        {
            REQUIRE(workflow.deleteChainIndex(workflow.chainCycleIds().size() - 1));
        }
        REQUIRE(workflow.chainCycleIds().empty());
        REQUIRE(workflow.canEnterTab(ui::WorkflowTab::ChainExport));

        ui::WorkflowModel libraryFirstWorkflow;
        REQUIRE_FALSE(libraryFirstWorkflow.hasDetectionResults());
        REQUIRE_FALSE(libraryFirstWorkflow.canEnterTab(ui::WorkflowTab::ChainExport));
        REQUIRE_FALSE(libraryFirstWorkflow.selectTab(ui::WorkflowTab::ChainExport));

        REQUIRE(libraryFirstWorkflow.addCycleToChain(cycleLabel(1)));
        REQUIRE(libraryFirstWorkflow.canEnterTab(ui::WorkflowTab::ChainExport));
        REQUIRE(libraryFirstWorkflow.selectTab(ui::WorkflowTab::ChainExport));
    }

    SECTION("Export enables when pooled chain meets target count")
    {
        REQUIRE(workflow.addCycleToChain(cycleLabel(1)));
        REQUIRE(workflow.addCycleToChain(cycleLabel(2)));
        REQUIRE(workflow.addCycleToChain(cycleLabel(3)));
        REQUIRE(workflow.addCycleToChain(cycleLabel(4)));

        REQUIRE(workflow.exportReadinessMessage().find("4/8") != std::string::npos);
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Export));

        auto settings = workflow.selectionSettings();
        settings.targetCount = 4;
        REQUIRE(workflow.setSelectionSettings(settings));
        REQUIRE(workflow.exportReadinessMessage().find("Export ready (1 chain x 4 cycles).") != std::string::npos);
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Export));

        for (int id = 5; id <= 10; ++id)
        {
            REQUIRE(workflow.addCycleToChain(cycleLabel(id)));
        }
        REQUIRE(workflow.exportReadinessMessage().find(
                    "Export ready: 2 chains x 4 cycles = 8 cycles (8 of 10 export chain cycles used, 2 ignored).") !=
                std::string::npos);
        REQUIRE(workflow.underfillDiagnostics().find(
                    "Requested total: 8 cycles (2 chains x 4)") != std::string::npos);

        auto unsupported = workflow.selectionSettings();
        unsupported.targetCount = 3;
        REQUIRE(workflow.setSelectionSettings(unsupported));
        REQUIRE(workflow.exportReadinessMessage().find("Target count 3 is unsupported") != std::string::npos);
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Export));
    }

    SECTION("Chain multiplier availability and clamping follow pooled export contract")
    {
        constexpr int kPowerOfTwoPool = 256;
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kPowerOfTwoPool, 8) == 32);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kPowerOfTwoPool, 16) == 16);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kPowerOfTwoPool, 32) == 8);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kPowerOfTwoPool, 64) == 4);

        constexpr int kNonPowerPool = 278;
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kNonPowerPool, 8) == 34);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kNonPowerPool, 16) == 17);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kNonPowerPool, 32) == 8);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kNonPowerPool, 64) == 4);

        constexpr int kSmallNonPowerPool = 93;
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kSmallNonPowerPool, 8) == 11);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kSmallNonPowerPool, 16) == 5);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kSmallNonPowerPool, 32) == 2);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kSmallNonPowerPool, 64) == 1);

        REQUIRE(core::constants::clampRequestedChainMultiplier(12, kNonPowerPool, 64) == 4);
        REQUIRE(core::constants::clampRequestedChainMultiplier(3, kNonPowerPool, 64) == 3);
        REQUIRE(core::constants::clampRequestedChainMultiplier(99, kNonPowerPool, 8) == 34);
        REQUIRE(core::constants::clampRequestedChainMultiplier(6, kSmallNonPowerPool, 16) == 5);
        REQUIRE(core::constants::clampRequestedChainMultiplier(2, kSmallNonPowerPool, 64) == 1);
        REQUIRE(core::constants::clampRequestedChainMultiplier(0, 20, 64) == 1);

        constexpr int kLargePool = 1024;
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kLargePool, 8) == 64);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kLargePool, 16) == 64);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kLargePool, 32) == 32);
        REQUIRE(core::constants::computeMaxVisibleChainMultiplier(kLargePool, 64) == 16);
        REQUIRE(core::constants::clampRequestedChainMultiplier(120, kLargePool, 8) == 64);
    }

    SECTION("Export derives the chain count automatically from the detected pool")
    {
        workflow.importSources({"audio/chains.wav"});
        auto selection = workflow.selectionSettings();
        selection.targetCount = kUnderfillTargetCount;
        REQUIRE(workflow.setSelectionSettings(selection));
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        workflow.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt,
                                   candidateSetForCount(kDetectedCyclesForChainSets));

        REQUIRE(workflow.chainCycleIds().empty());
        const auto expectedChains = kDetectedCyclesForChainSets / kUnderfillTargetCount;
        CHECK(workflow.maxChainMultiplier() == expectedChains);
        CHECK(workflow.effectiveChainMultiplier() == expectedChains);

        std::vector<int> chainSet(expectedChains * kUnderfillTargetCount);
        std::iota(chainSet.begin(), chainSet.end(), 1);
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::GenerateChainSet));
        workflow.completeOperation(ui::WorkerOperation::GenerateChainSet, true, std::nullopt, chainSet);
        CHECK(workflow.chainCycleIds().size() == chainSet.size());

        selection = workflow.selectionSettings();
        selection.targetCount = kExpandedTargetCount;
        REQUIRE(workflow.setSelectionSettings(selection));
        CHECK(workflow.effectiveChainMultiplier() ==
              kDetectedCyclesForChainSets / kExpandedTargetCount);
    }

    SECTION("Detected cycle corrections preserve identity, gaps, and per-candidate spans")
    {
        workflow.importSources({"audio/source.wav"});
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        auto candidates = candidateSetForCount(kManualIndependentCycleCount);
        workflow.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt,
                                   candidates);

        const auto cycle2Id = workflow.getCycleId(1);
        const auto cycle3Id = workflow.getCycleId(2);
        REQUIRE(cycle2Id == "Cycle 2");
        REQUIRE(cycle3Id == "Cycle 3");
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{100, 180});
        REQUIRE(workflow.effectiveCycleSpan(cycle3Id) == std::pair{200, 280});

        REQUIRE(workflow.editCycleBoundaries(cycle3Id, 120, 190));
        REQUIRE(workflow.hasCycleCorrections());
        REQUIRE(workflow.effectiveCycleSpan(cycle3Id) == std::pair{120, 190});
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{100, 180});

        REQUIRE(workflow.editCycleBoundaries(cycle2Id, 150, 260));
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{150, 260});
        REQUIRE(workflow.effectiveCycleSpan(cycle3Id) == std::pair{120, 190});
        REQUIRE(workflow.undo());
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{100, 180});
        REQUIRE(workflow.redo());
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{150, 260});

        workflow.setCycleQuality({cycle2Id}, false);
        workflow.setCycleNotes(cycle2Id, "Keep the source position.");
        workflow.resetCycleCorrections();
        REQUIRE_FALSE(workflow.hasCycleCorrections());
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{100, 180});
        const auto curation = workflow.getCycleCuration(cycle2Id);
        REQUIRE_FALSE(curation.isGood);
        REQUIRE(curation.notes == "Keep the source position.");
        REQUIRE(workflow.undo());
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{150, 260});
        REQUIRE(workflow.redo());
        REQUIRE(workflow.effectiveCycleSpan(cycle2Id) == std::pair{100, 180});
    }

    SECTION("Candidate removal is batched, removes chain occurrences, and participates in undo")
    {
        commitDetectedCycles(workflow, candidateSetForCount(kManualIndependentCycleCount));

        const auto removedId = workflow.getCycleId(1);
        REQUIRE(workflow.addCycleToChain(cycleLabel(2)));
        workflow.setCycleQuality({removedId}, false);
        REQUIRE(workflow.removeCycles({1, 1}));
        REQUIRE(std::find(workflow.availableCycleIds().begin(), workflow.availableCycleIds().end(), removedId) ==
                workflow.availableCycleIds().end());
        REQUIRE(std::find(workflow.chainCycleIds().begin(), workflow.chainCycleIds().end(), removedId) ==
                workflow.chainCycleIds().end());
        REQUIRE(workflow.getCycleCuration(removedId).isGood);
        REQUIRE(workflow.undo());
        REQUIRE(std::find(workflow.availableCycleIds().begin(), workflow.availableCycleIds().end(), removedId) !=
                workflow.availableCycleIds().end());
        REQUIRE_FALSE(workflow.getCycleCuration(removedId).isGood);
    }
}

TEST_CASE("Workflow tabs, import, region and diagnostics", "[ui][workflow][import][region][preview][detect][recovery][unicode]")
{
    ui::WorkflowModel workflow;

    SECTION("Workflow tab gating and action matrix")
    {
        REQUIRE(workflow.currentTab() == ui::WorkflowTab::Import);
        REQUIRE_FALSE(workflow.canEnterTab(ui::WorkflowTab::DetectAnalyze));
        REQUIRE_FALSE(workflow.selectTab(ui::WorkflowTab::DetectAnalyze));
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Analyze));

        workflow.importSources({"audio/source.wav"});
        REQUIRE(workflow.canEnterTab(ui::WorkflowTab::DetectAnalyze));
        REQUIRE(workflow.selectTab(ui::WorkflowTab::DetectAnalyze));
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Analyze));

        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Running);
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Cancel));
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Undo));
        REQUIRE_FALSE(workflow.beginOperation(ui::WorkerOperation::Export));

        workflow.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt,
                                   candidateSetForCount(kDetectedCyclesForUiTests));
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(workflow.hasDetectionResults());
        REQUIRE(workflow.canEnterTab(ui::WorkflowTab::ChainExport));
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Repick));
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::GenerateChainSet));
        REQUIRE(workflow.chainCycleIds().empty());
        REQUIRE_FALSE(workflow.isActionEnabled(ui::ShortcutAction::Export));
        for (int id = 1; id <= workflow.selectionSettings().targetCount; ++id)
        {
            REQUIRE(workflow.addCycleToChain(cycleLabel(id)));
        }
        REQUIRE(workflow.isActionEnabled(ui::ShortcutAction::Export));

        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Export));
        workflow.completeOperation(ui::WorkerOperation::Export, false, core::ErrorCode::ExportWriteFailed);
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(workflow.lastError().has_value());
        REQUIRE(workflow.lastError()->code == core::ErrorCode::ExportWriteFailed);
        REQUIRE(workflow.lastErrorDetail().empty());
        for (const auto action : {ui::ShortcutAction::ImportFiles, ui::ShortcutAction::Analyze,
                                  ui::ShortcutAction::Repick, ui::ShortcutAction::GenerateChainSet,
                                  ui::ShortcutAction::Export})
        {
            CHECK(workflow.isActionEnabled(action));
        }

        workflow.dismissError();
        REQUIRE_FALSE(workflow.lastError().has_value());
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        const std::string analyzeFailureDetail = "Not enough cycles: no voiced frames met consensus threshold 0.60.";
        workflow.completeOperation(ui::WorkerOperation::Analyze, false,
                                   core::ErrorCode::NotEnoughCyclesAfterDetection, std::nullopt, std::nullopt,
                                   analyzeFailureDetail);
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(workflow.lastErrorDetail() == analyzeFailureDetail);
        REQUIRE(workflow.status().detectGuidance == analyzeFailureDetail);
        REQUIRE(workflow.recoverableDiagnostics().back().find(analyzeFailureDetail) != std::string::npos);

        workflow.dismissError();
        REQUIRE(workflow.lastErrorDetail().empty());
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        workflow.completeOperation(ui::WorkerOperation::Analyze, false,
                                   core::ErrorCode::NotEnoughCyclesAfterDetection, std::nullopt, std::nullopt,
                                   analyzeFailureDetail);
        REQUIRE(workflow.lastErrorDetail() == analyzeFailureDetail);
        REQUIRE_FALSE(workflow.hasDetectionResults());
        REQUIRE(workflow.chainCycleIds().empty());
        REQUIRE_FALSE(workflow.beginOperation(ui::WorkerOperation::Export));
    }

    SECTION("Import workflow keeps queue, recent files, unavailable markers, and busy drop feedback deterministic")
    {
        ui::WorkflowModel formatWorkflow;
        formatWorkflow.importSources({"audio/a.aif", "audio/b.AIFF", "audio/c.ogg", "audio/d.txt"});
        CHECK(formatWorkflow.activeSource() == "audio/a.aif");
        CHECK(formatWorkflow.queuedSources() == std::vector<std::filesystem::path>{"audio/b.AIFF", "audio/c.ogg"});

        workflow.importSources({"audio/first.wav", "audio/second.flac", "audio/third.mp3"});
        REQUIRE(workflow.activeSource() == "audio/first.wav");
        REQUIRE(workflow.queuedSources() == std::vector<std::filesystem::path>{"audio/second.flac", "audio/third.mp3"});
        REQUIRE(workflow.recentFiles().size() == 3);

        workflow.importSources({"audio/first.wav"});
        REQUIRE(workflow.recentFiles().front().path == "audio/first.wav");
        REQUIRE(workflow.recentFiles().size() == 3);

        workflow.markRecentFileAvailable("audio/second.flac", false);
        const auto unavailableIt = std::find_if(workflow.recentFiles().begin(), workflow.recentFiles().end(),
                                                [](const ui::RecentFileEntry &entry) {
                                                    return entry.path == "audio/second.flac";
                                                });
        REQUIRE(unavailableIt != workflow.recentFiles().end());
        REQUIRE_FALSE(unavailableIt->available);
        workflow.removeRecentFile("audio/third.mp3");
        REQUIRE(workflow.recentFiles().size() == 2);

        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        REQUIRE_FALSE(workflow.dropSources({"audio/busy.wav"}));
        REQUIRE(workflow.hasBusyDropFeedback());
        REQUIRE(workflow.status().importGuidance.find("Drop rejected") != std::string::npos);
        REQUIRE_FALSE(workflow.recoverableDiagnostics().empty());
    }

    SECTION("Analysis region resets on source replacement and clamps deterministically")
    {
        workflow.importSources({"audio/source.wav"});
        REQUIRE(workflow.setAnalysisRegion(
            ui::AnalysisRegion{kRegionStartSample, kRegionEndSample, true}, kRegionSampleCount));
        const auto region = workflow.analysisRegion();
        REQUIRE(region.enabled);
        REQUIRE(region.startSample == kRegionStartSample);
        REQUIRE(region.endSample == kRegionEndSample);

        REQUIRE(workflow.setAnalysisRegion(ui::AnalysisRegion{-10, 99999, true}, kRegionSampleCount));
        const auto clamped = workflow.analysisRegion();
        REQUIRE(clamped.startSample == 0);
        REQUIRE(clamped.endSample == kRegionSampleCount);

        workflow.importSources({"audio/replaced.wav"});
        const auto reset = workflow.analysisRegion();
        REQUIRE_FALSE(reset.enabled);
        REQUIRE(reset.startSample == 0);
        REQUIRE(reset.endSample == 0);
    }

    SECTION("Preview and device behavior stay idle-safe and stop before background jobs")
    {
        commitDetectedCycles(workflow, candidateSetForCount(kDetectedCyclesForUiTests));

        workflow.setFocusedCycleId(3);
        REQUIRE(workflow.startPreview());
        REQUIRE(workflow.preview().active);

        workflow.setPreviewGainDb(10.0f);
        REQUIRE(workflow.preview().gainDb == Approx(core::constants::kPreviewGainMaxDb));
        REQUIRE(workflow.applyPreviewDevice("usb", 96000.0f));
        REQUIRE(workflow.preview().deviceSampleRate == Approx(96000.0f));

        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Repick));
        REQUIRE_FALSE(workflow.preview().active);
        workflow.requestCancel();
        workflow.finishCancel();

        REQUIRE(workflow.startPreview());
        workflow.previewDeviceDisconnected("Preview device changed. Restart preview explicitly.");
        REQUIRE_FALSE(workflow.preview().active);
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(workflow.status().detailLine.find("Restart preview explicitly") != std::string::npos);
        REQUIRE_FALSE(workflow.recoverableDiagnostics().empty());
    }

    SECTION("Resetting the working region selects the whole source without enabling it")
    {
        workflow.importSources({"audio/region.wav"});
        REQUIRE(workflow.setAnalysisRegion({kRegionStartSample, kRegionEndSample, true}, kRegionSampleCount));

        workflow.resetAnalysisRegion();
        static_cast<void>(workflow.setAnalysisRegion(workflow.analysisRegion(), kRegionSampleCount));

        CHECK(workflow.analysisRegion().startSample == 0);
        CHECK(workflow.analysisRegion().endSample == kRegionSampleCount);
        CHECK_FALSE(workflow.analysisRegion().enabled);
    }

    SECTION("Analysis failure without detail shows the error message on the Detect tab")
    {
        workflow.importSources({"audio/failure.wav"});
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        workflow.completeOperation(ui::WorkerOperation::Analyze, false, core::ErrorCode::InvalidAudio);

        REQUIRE(workflow.lastError().has_value());
        CHECK(workflow.status().detectGuidance == workflow.lastError()->message);
    }

    SECTION("Underfill diagnostics, crash recovery notice, and deterministic shortcut mapping are surfaced")
    {
        commitDetectedCycles(workflow, candidateSetForCount(kDetectedCyclesForUiTests));
        auto selectionSettings = workflow.selectionSettings();
        selectionSettings.targetCount = kUnderfillTargetCount;
        REQUIRE(workflow.setSelectionSettings(selectionSettings));
        REQUIRE_FALSE(workflow.beginOperation(ui::WorkerOperation::Export));
        REQUIRE(workflow.lastError()->code == core::ErrorCode::UnderfilledSelectionExportBlocked);
        REQUIRE(workflow.underfillDiagnostics().find("Requested total:") != std::string::npos);

        workflow.showCrashNotice("crash-a", "2026-03-12T09:00:00Z", "Worker fault",
                                 "%APPDATA%/WaveformCycles/crashdumps/crash-a");
        REQUIRE(workflow.crashNotice().has_value());
        REQUIRE_FALSE(workflow.crashNotice()->dismissed);
        workflow.dismissCrashNotice("crash-a");
        REQUIRE(workflow.crashNotice()->dismissed);

        REQUIRE(workflow.resolveShortcut(true, false, false, 'O') == ui::ShortcutAction::ImportFiles);
        REQUIRE(workflow.resolveShortcut(true, true, false, 'G') == ui::ShortcutAction::GenerateChainSet);
        REQUIRE(workflow.resolveShortcut(true, false, true, 'E') == ui::ShortcutAction::None);
        REQUIRE(workflow.resolveShortcut(false, false, false, 27) == ui::ShortcutAction::Cancel);
        REQUIRE(workflow.resolveShortcut(true, false, false, ',') == ui::ShortcutAction::OpenDeviceSettings);
        REQUIRE(workflow.resolveShortcut(true, false, false, '=') == ui::ShortcutAction::ZoomIn);
        REQUIRE(workflow.resolveShortcut(true, true, false, '+') == ui::ShortcutAction::ZoomIn);
        REQUIRE(workflow.resolveShortcut(true, false, false, '-') == ui::ShortcutAction::ZoomOut);
        REQUIRE(workflow.resolveShortcut(true, false, false, 'I') == ui::ShortcutAction::IncludeCycle);
        REQUIRE(workflow.resolveShortcut(true, true, false, 'I') == ui::ShortcutAction::ExcludeCycle);
        REQUIRE(workflow.resolveShortcut(true, false, false, '1') == ui::ShortcutAction::ShowImportTab);
        REQUIRE(workflow.resolveShortcut(true, false, false, '4') == ui::ShortcutAction::ShowExportTab);
        REQUIRE(workflow.resolveShortcut(false, false, false, 'I') == ui::ShortcutAction::None);
        REQUIRE(workflow.resolveShortcut(true, false, true, '=') == ui::ShortcutAction::None);
        REQUIRE(workflow.resolveShortcut(true, false, false, 'A') == ui::ShortcutAction::SelectAllCycles);
        REQUIRE(workflow.resolveShortcut(true, false, false, 'a') == ui::ShortcutAction::SelectAllCycles);
        REQUIRE(workflow.resolveShortcut(true, false, true, 'A') == ui::ShortcutAction::None);
        REQUIRE(workflow.resolveShortcut(false, false, true, 27) == ui::ShortcutAction::Cancel);
    }

    SECTION("WorkflowModel preserves ASCII and non-ASCII source paths on import")
    {
        const auto verifyImportPreservesPaths = [](const std::filesystem::path &primaryPath,
                                                   const std::filesystem::path &queuedPath) {
            ui::WorkflowModel workflow;

            workflow.importSources({primaryPath, queuedPath});
            REQUIRE((workflow.activeSource() == primaryPath));
            REQUIRE((workflow.queuedSources() == std::vector<std::filesystem::path>{queuedPath}));
            REQUIRE(workflow.recentFiles().size() == 2U);
            REQUIRE((workflow.recentFiles().front().path == queuedPath));
            REQUIRE((workflow.recentFiles().back().path == primaryPath));

            workflow.markRecentFileAvailable(queuedPath, false);
            const auto queuedIt = std::find_if(workflow.recentFiles().begin(), workflow.recentFiles().end(),
                                               [&queuedPath](const ui::RecentFileEntry &entry) {
                                                   return entry.path == queuedPath;
                                               });
            REQUIRE(queuedIt != workflow.recentFiles().end());
            REQUIRE_FALSE(queuedIt->available);

            workflow.removeRecentFile(queuedPath);
            REQUIRE(workflow.recentFiles().size() == 1U);
            REQUIRE((workflow.recentFiles().front().path == primaryPath));
        };

        verifyImportPreservesPaths(std::filesystem::path(L"audio\\first.wav"),
                                   std::filesystem::path(L"audio\\second.wav"));

        verifyImportPreservesPaths(
            std::filesystem::path(L"Users\\Pawe\u0142\\za\u017c\u00f3\u0142\u0107_\u03a9\u03bc\u03ad\u03b3\u03b1_\u65e5\u672c\\first.wav"),
            std::filesystem::path(L"Users\\Pawe\u0142\\za\u017c\u00f3\u0142\u0107_\u03a9\u03bc\u03ad\u03b3\u03b1_\u65e5\u672c\\second_\U0001F3B5.wav"));

        const std::filesystem::path original(
            L"Users\\Pawe\u0142\\za\u017c\u00f3\u0142\u0107_\u03a9\u03bc\u03ad\u03b3\u03b1_\u65e5\u672c\\clip_\U0001F3B5.wav");
        const juce::String displayed = ui::helpers::displayText(original);
        const std::string utf8 = displayed.toStdString();
        REQUIRE(utf8 == core::storage::pathToUtf8(original));
        REQUIRE(juce::String::fromUTF8(utf8.data(), static_cast<int>(utf8.size())) == displayed);

        const auto absolutePath = wfcttl::tests::uniqueNonAsciiTempRoot("juce_path") / L"clip_\U0001F3B5.wav";
        REQUIRE(absolutePath.is_absolute());
        REQUIRE(ui::helpers::pathFromJuceFile(ui::helpers::juceFileFromPath(absolutePath)) == absolutePath);
    }

    SECTION("A source load failure stays on the Import tab until the source changes")
    {
        workflow.importSources({"audio/broken.wav"});
        const auto readyGuidance = workflow.status().importGuidance;
        const auto error = core::makeError(core::ErrorCode::InvalidAudio);

        workflow.reportSourceLoadFailure(error);
        CHECK(workflow.status().importGuidance.find(error.message) != std::string::npos);
        CHECK(workflow.runtimeState() == ui::RuntimeState::Idle);

        workflow.importSources({"audio/source.wav"});
        CHECK(workflow.status().importGuidance == readyGuidance);
    }
}
