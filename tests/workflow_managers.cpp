// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <limits>
#include <utility>

#include <juce_core/juce_core.h>

#include "core/constants.h"
#include "core/json.h"
#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_chain_manager.h"
#include "ui/workflow_history_manager.h"
#include "ui/workflow_model.h"
#include "ui/preview_coordinator.h"
#include "ui/workflow_navigator.h"
#include "ui/workflow_settings_manager.h"

namespace ui = david303ttl::wfcTTL::ui;
namespace core = david303ttl::wfcTTL::core;

namespace {

constexpr float kWorkflowModelStatusRefreshSampleRateHz = 48000.0f;
constexpr int kDetectedCycleCount = 4;
constexpr int kDetectedCycleLengthSamples = 128;

}

TEST_CASE("Workflow managers and working region snapshot", "[ui][workflow][navigator][settings-manager][model][status-refresh][history-manager][chain-manager][region-snapshot][validation][working-region]")
{
    SECTION("Saved output IDs follow the device when enumeration order changes")
    {
        using Coordinator = ui::PreviewCoordinator;
        const std::string preferred = "USB";
        std::vector<david303ttl::wfcTTL::app::PreviewDeviceOption> devices{
            {"internal", "Internal"}, {preferred, "Interface"}};
        REQUIRE(Coordinator::itemForDevice(devices, preferred) == Coordinator::kFirstHardwareItemId + 1);
        std::reverse(devices.begin(), devices.end());
        REQUIRE(Coordinator::itemForDevice(devices, preferred) == Coordinator::kFirstHardwareItemId);
        REQUIRE(Coordinator::itemForDevice(devices, "missing") == Coordinator::kUnavailableOutputItemId);
    }

    SECTION("Startup without hardware retains the unavailable output preference")
    {
        ui::WorkflowModel model;
        ui::PreviewCoordinator coordinator(model, david303ttl::wfcTTL::app::HostAudio::Offline, {});
        REQUIRE(coordinator.restoreOutputDevice(core::constants::kSystemOutputDeviceId));
        REQUIRE_FALSE(coordinator.restoreOutputDevice("unavailable"));
        REQUIRE(model.preview().preferredDeviceId == "unavailable");
        REQUIRE_FALSE(coordinator.applySelectedOutput(ui::PreviewCoordinator::kFirstHardwareItemId));
    }

    SECTION("Navigator, settings, history and chain managers keep workflow state and refresh the model status")
    {
        ui::WorkflowNavigator navigator;
        ui::WorkflowTab currentTab = ui::WorkflowTab::Import;
        constexpr ui::WorkflowNavigator::TabEligibility noSourceNoResults{};
        constexpr ui::WorkflowNavigator::TabEligibility sourceOnly{true, false, false};
        constexpr ui::WorkflowNavigator::TabEligibility detectionOnly{false, true, false};
        constexpr ui::WorkflowNavigator::TabEligibility chainOnly{false, false, true};

        REQUIRE(navigator.canEnterTab(ui::WorkflowTab::Import, noSourceNoResults));
        REQUIRE(navigator.canEnterTab(ui::WorkflowTab::CycleLibrary, noSourceNoResults));
        REQUIRE_FALSE(navigator.canEnterTab(ui::WorkflowTab::DetectAnalyze, noSourceNoResults));
        REQUIRE_FALSE(navigator.canEnterTab(ui::WorkflowTab::ChainExport, noSourceNoResults));
        REQUIRE(navigator.canEnterTab(ui::WorkflowTab::DetectAnalyze, sourceOnly));
        REQUIRE(navigator.canEnterTab(ui::WorkflowTab::ChainExport, detectionOnly));
        REQUIRE(navigator.canEnterTab(ui::WorkflowTab::ChainExport, chainOnly));

        REQUIRE(navigator.selectTab(ui::WorkflowTab::DetectAnalyze, sourceOnly, currentTab));
        REQUIRE(currentTab == ui::WorkflowTab::DetectAnalyze);
        REQUIRE_FALSE(navigator.selectTab(ui::WorkflowTab::ChainExport, noSourceNoResults, currentTab));
        REQUIRE(navigator.selectTab(ui::WorkflowTab::ChainExport, chainOnly, currentTab));
        REQUIRE(currentTab == ui::WorkflowTab::ChainExport);
        REQUIRE_FALSE(navigator.selectTab(ui::WorkflowTab::DetectAnalyze, detectionOnly, currentTab));
        REQUIRE(currentTab == ui::WorkflowTab::ChainExport);

        ui::WorkflowSettingsManager manager;

        auto selection = manager.selectionSettings();
        selection.targetCount = 12;
        REQUIRE(manager.setSelectionSettings(selection));

        auto exportSettings = manager.exportSettings();
        exportSettings.frameLength = wfcttl::tests::kDigitaktFrameLenC2;
        REQUIRE(manager.setExportSettings(exportSettings));

        manager.setCurrentTier(ui::ProductTab::DetectAnalyze, ui::SettingsTier::Advanced);
        REQUIRE(manager.currentTier(ui::ProductTab::DetectAnalyze) == ui::SettingsTier::Advanced);

        const auto snapshot = manager.snapshot();
        manager.resetToDefaults();
        manager.resetTierState();
        manager.restoreFromSnapshot(snapshot);
        manager.setCurrentTier(ui::ProductTab::DetectAnalyze, ui::SettingsTier::Advanced);

        REQUIRE(manager.selectionSettings().targetCount == 12);
        REQUIRE(manager.exportSettings().frameLength == wfcttl::tests::kDigitaktFrameLenC2);
        REQUIRE(manager.currentTier(ui::ProductTab::DetectAnalyze) == ui::SettingsTier::Advanced);

        ui::WorkflowModel model;

        REQUIRE(model.status().detailLine.find("pending") != std::string::npos);
        REQUIRE(model.status().libraryGuidance == "Cycle library is empty until analysis commits.");

        REQUIRE(model.applyPreviewDevice("system-default", kWorkflowModelStatusRefreshSampleRateHz));
        REQUIRE(model.status().detailLine.find("48 kHz") != std::string::npos);

        model.importSources({"audio/source.wav"});
        REQUIRE(model.beginOperation(ui::WorkerOperation::Analyze));
        ui::DetectionCandidateSet candidates{kDetectedCycleCount * kDetectedCycleLengthSamples, {}};
        for (int index = 0; index < kDetectedCycleCount; ++index)
        {
            candidates.candidates.push_back({ui::WorkflowChainManager::makeCycleLabel(index + 1),
                                             index * kDetectedCycleLengthSamples,
                                             (index + 1) * kDetectedCycleLengthSamples});
        }
        model.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt, std::move(candidates));
        REQUIRE(model.status().libraryGuidance == "Edit chain content manually. Duplicates are allowed in a single chain.");

        ui::WorkflowHistoryManager history;

        ui::WorkflowHistoryState firstState;
        firstState.chainCycleIds = {"Cycle 1"};
        firstState.chainDirty = false;
        firstState.focusedCycleId = 1;

        history.push(firstState);
        REQUIRE(history.canUndo());
        REQUIRE_FALSE(history.canRedo());

        ui::WorkflowHistoryState currentState;
        currentState.chainCycleIds = {"Cycle 1", "Cycle 2"};
        currentState.chainDirty = true;
        currentState.focusedCycleId = 2;

        ui::WorkflowHistoryState restoredState;
        REQUIRE(history.undo(currentState, restoredState));
        REQUIRE(restoredState.chainCycleIds == std::vector<std::string>{"Cycle 1"});
        REQUIRE_FALSE(restoredState.chainDirty);
        REQUIRE(restoredState.focusedCycleId == 1);
        REQUIRE_FALSE(history.canUndo());
        REQUIRE(history.canRedo());

        ui::WorkflowHistoryState redoState;
        REQUIRE(history.redo(restoredState, redoState));
        REQUIRE(redoState.chainCycleIds == std::vector<std::string>{"Cycle 1", "Cycle 2"});
        REQUIRE(redoState.chainDirty);
        REQUIRE(redoState.focusedCycleId == 2);

        ui::WorkflowChainManager chain;

        chain.setChainFromCycleIds({3, 0, 1, -2, 2}, 3);
        REQUIRE(chain.chainCycleIds() == std::vector<std::string>{"Cycle 3", "Cycle 1", "Cycle 2"});
        chain.clear();

        REQUIRE(chain.addCycleToChain("Cycle 3"));
        REQUIRE(chain.addCycleToChain("Cycle 1"));
        REQUIRE(chain.addCycleToChain("Cycle 2"));
        REQUIRE_FALSE(chain.addCycleToChain("Cycle 0"));
        REQUIRE_FALSE(chain.addCycleToChain("not-a-reference"));
        REQUIRE(chain.chainCycleIds().size() == 3);

        REQUIRE(chain.sortChain(ui::ChainSortMode::CycleIdAscending));
        REQUIRE(chain.chainCycleIds().front() == "Cycle 1");
        REQUIRE(chain.chainCycleIds().back() == "Cycle 3");

        REQUIRE(chain.moveChainIndex(0, 2));
        REQUIRE(chain.chainCycleIds().back() == "Cycle 1");
        REQUIRE(chain.swapChainIndices(0, 1));
        REQUIRE(chain.deleteChainIndex(2));
        REQUIRE(chain.chainCycleIds().size() == 2);

        chain.setChainCycleIds({"Cycle 2", "invalid-label"});
        REQUIRE_FALSE(chain.sortChain(ui::ChainSortMode::CycleIdAscending));

        chain.setChainCycleIds({"Cycle 1", "abcdef0123/1", "0123456789/1"});
        const std::unordered_map<std::string, ui::ChainCycleSortFeatures> features{
            {"Cycle 1", {300.0f, 0.0f, 0.0f}}, {"abcdef0123/1", {100.0f, 0.0f, 0.0f}}, {"0123456789/1", {200.0f, 0.0f, 0.0f}}};
        REQUIRE(chain.sortChain(ui::ChainSortMode::CentroidAscending, features));
        REQUIRE(chain.chainCycleIds() == std::vector<std::string>{"abcdef0123/1", "0123456789/1", "Cycle 1"});
        const auto sourceSortInput = chain.chainCycleIds();
        REQUIRE_FALSE(chain.sortChain(ui::ChainSortMode::SourceAscending, features));
        REQUIRE_FALSE(chain.sortChain(ui::ChainSortMode::SourceDescending, features));
        REQUIRE(chain.chainCycleIds() == sourceSortInput);
    }

    SECTION("WorkingRegionSnapshot applies defaults, clamps bounds and round-trips through JSON")
    {
        const ui::WorkingRegionSnapshot defaults;
        REQUIRE(defaults.regionStartSeconds == 0.0);
        REQUIRE(defaults.regionEndSeconds == 0.0);
        REQUIRE(defaults.usesPresetDuration);
        REQUIRE(defaults.presetDurationSeconds == 30);
        REQUIRE(defaults.viewportStartSeconds == 0.0);
        REQUIRE(defaults.viewportEndSeconds == 0.0);

        REQUIRE(ui::WorkingRegionSnapshot::isValidPresetDuration(15));
        REQUIRE(ui::WorkingRegionSnapshot::isValidPresetDuration(30));
        REQUIRE(ui::WorkingRegionSnapshot::isValidPresetDuration(60));
        REQUIRE_FALSE(ui::WorkingRegionSnapshot::isValidPresetDuration(0));
        REQUIRE_FALSE(ui::WorkingRegionSnapshot::isValidPresetDuration(10));
        REQUIRE_FALSE(ui::WorkingRegionSnapshot::isValidPresetDuration(45));
        REQUIRE_FALSE(ui::WorkingRegionSnapshot::isValidPresetDuration(90));
        REQUIRE_FALSE(ui::WorkingRegionSnapshot::isValidPresetDuration(-30));

        ui::WorkingRegionSnapshot negative;
        negative.regionStartSeconds = -5.0;
        negative.regionEndSeconds = -2.0;
        negative.viewportStartSeconds = -10.0;
        negative.viewportEndSeconds = -5.0;
        negative.validateAndApplyDefaults();
        REQUIRE(negative.regionStartSeconds == 0.0);
        REQUIRE(negative.regionEndSeconds == 0.0);
        REQUIRE(negative.viewportStartSeconds == 0.0);
        REQUIRE(negative.viewportEndSeconds == 0.0);

        ui::WorkingRegionSnapshot inverted;
        inverted.regionStartSeconds = 30.0;
        inverted.regionEndSeconds = 10.0;
        inverted.viewportStartSeconds = 60.0;
        inverted.viewportEndSeconds = 20.0;
        inverted.validateAndApplyDefaults();
        REQUIRE(inverted.regionStartSeconds == 10.0);
        REQUIRE(inverted.regionEndSeconds == 30.0);
        REQUIRE(inverted.viewportStartSeconds == 20.0);
        REQUIRE(inverted.viewportEndSeconds == 60.0);

        ui::WorkingRegionSnapshot invalidPreset;
        invalidPreset.presetDurationSeconds = 45;
        invalidPreset.validateAndApplyDefaults();
        REQUIRE(invalidPreset.presetDurationSeconds == 30);

        ui::WorkingRegionSnapshot multiple;
        multiple.regionStartSeconds = -10.0;
        multiple.regionEndSeconds = -5.0;
        multiple.presetDurationSeconds = 100;
        multiple.viewportStartSeconds = 50.0;
        multiple.viewportEndSeconds = 10.0;
        multiple.validateAndApplyDefaults();
        REQUIRE(multiple.regionStartSeconds == 0.0);
        REQUIRE(multiple.regionEndSeconds == 0.0);
        REQUIRE(multiple.presetDurationSeconds == 30);
        REQUIRE(multiple.viewportStartSeconds == 10.0);
        REQUIRE(multiple.viewportEndSeconds == 50.0);

        ui::WorkingRegionSnapshot valid;
        valid.regionStartSeconds = 10.0;
        valid.regionEndSeconds = 40.0;
        valid.presetDurationSeconds = 60;
        valid.viewportStartSeconds = 5.0;
        valid.viewportEndSeconds = 45.0;
        valid.validateAndApplyDefaults();
        REQUIRE(valid.regionStartSeconds == 10.0);
        REQUIRE(valid.regionEndSeconds == 40.0);
        REQUIRE(valid.presetDurationSeconds == 60);
        REQUIRE(valid.viewportStartSeconds == 5.0);
        REQUIRE(valid.viewportEndSeconds == 45.0);

        ui::WorkingRegionSnapshot nonFinite;
        nonFinite.regionStartSeconds = std::numeric_limits<double>::infinity();
        nonFinite.regionEndSeconds = -std::numeric_limits<double>::infinity();
        nonFinite.viewportStartSeconds = std::numeric_limits<double>::quiet_NaN();
        nonFinite.viewportEndSeconds = -1.0;
        nonFinite.validateAndApplyDefaults();
        REQUIRE(nonFinite.regionStartSeconds == 0.0);
        REQUIRE(nonFinite.regionEndSeconds == 0.0);
        REQUIRE(nonFinite.viewportStartSeconds == 0.0);
        REQUIRE(nonFinite.viewportEndSeconds == 0.0);

        ui::WorkingRegionSnapshot original;
        original.regionStartSeconds = 12.5;
        original.regionEnabled = true;
        original.regionEndSeconds = 42.5;
        original.usesPresetDuration = false;
        original.presetDurationSeconds = 60;
        original.viewportStartSeconds = 5.0;
        original.viewportEndSeconds = 55.0;

        const core::json::Reader reader(original.toVar());
        REQUIRE(ui::WorkingRegionSnapshot::read(reader) == original);
        REQUIRE_FALSE(reader.failed());

        auto missing = original.toVar();
        missing.getDynamicObject()->removeProperty("region_enabled");
        const core::json::Reader missingReader(missing);
        static_cast<void>(ui::WorkingRegionSnapshot::read(missingReader));
        REQUIRE(missingReader.error() == "'region_enabled' is missing; expected true or false");
    }
}
