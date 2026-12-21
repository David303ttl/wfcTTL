// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <utility>

#include "core/app_version.h"
#include "dsp/loop_conditioning.h"
#include "export/packager_internal.h"
#include "pipeline/library/library_writer.h"
#include "io/audio_file_loader.h"
#include "diagnostic_log_test_utils.h"
#include "test_utils.h"
#include "ui/shortcut_bindings.h"
#include "ui/helpers/data_helpers.h"
#include "ui/helpers/path_helpers.h"
#include "ui/main-panel_ui_ids.h"
#include "pipeline/settings.h"
#include "ui/main-panel.h"
#include "ui/operations/workflow_message_callback.h"
#include "ui/app_editor.h"
#include "ui/workflow_chain_manager.h"
#include "wav_test_utils.h"

#include <windows.h>

namespace ui = david303ttl::wfcTTL::ui;
namespace core = david303ttl::wfcTTL::core;
namespace detection = david303ttl::wfcTTL::detection;
namespace dsp = david303ttl::wfcTTL::dsp;
namespace exporting = david303ttl::wfcTTL::exporting;
namespace io = david303ttl::wfcTTL::io;
namespace panel_ids = david303ttl::wfcTTL::ui::panel_ids;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace selection = david303ttl::wfcTTL::selection;

namespace {
constexpr int kSeededCycleCount = 96;
constexpr int kSelectedChainRow = 2;
constexpr int kSinePeriodSamples = 437;
constexpr int kSineCycles = 80;
constexpr int kRecentSampleRate = 48000;
constexpr size_t kSilentGapSamples = 8192U;
constexpr int kPresetMinCycleLength = 300;
constexpr float kRejectEveryCycleRms = 1.0f;
constexpr int kCyclesPerChain = 16;
constexpr int kChainCount = 3;
constexpr int kCyclesPerExcludingChain = 8;
constexpr int kPickableCycles = 20;
constexpr int kBankFrameLength = 512;
constexpr std::array kStoredCycleLengths{256, 288, 320, 352};
constexpr int kStoredCycleCount = static_cast<int>(kStoredCycleLengths.size());
constexpr int kRegionStart = 15000;
constexpr int kRegionEnd = 30000;
constexpr float kRegionJumpZoom = 0.5f;
constexpr auto kWorkerTimeout = std::chrono::seconds(60);
constexpr auto kWorkerPollInterval = std::chrono::milliseconds(10);

void dispatchPendingMessages()
{
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
        DispatchMessageW(&message);
    }
}

template <typename Done>
bool dispatchUntil(const Done &done)
{
    const auto deadline = std::chrono::steady_clock::now() + kWorkerTimeout;
    dispatchPendingMessages();
    while (!done() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(kWorkerPollInterval);
        dispatchPendingMessages();
    }
    return done();
}

struct PanelHarness
{
    explicit PanelHarness(const char *name) : PanelHarness(wfcttl::tests::uniqueTempRoot(name)) {}
    explicit PanelHarness(const std::filesystem::path &root) : dataRoot(root) {}

    [[nodiscard]] ui::MainPanel &panel() { return *editor.mainPanel; }
    [[nodiscard]] ui::WorkflowModel &workflow() { return panel().workflowModel(); }

    void seedChain()
    {
        workflow().importSources({dataRoot / "chain.wav"});
        commitSeededAnalysis();
        for (int i = 0; i < workflow().selectionSettings().targetCount; ++i)
        {
            REQUIRE(workflow().addCycleToChain(workflow().getCycleId(i)));
        }
        panel().refreshView();
    }

    void commitSeededAnalysis()
    {
        ui::DetectionCandidateSet candidates{kSeededCycleCount * kSinePeriodSamples, {}};
        for (int index = 0; index < kSeededCycleCount; ++index)
        {
            candidates.candidates.push_back({ui::WorkflowChainManager::makeCycleLabel(index + 1),
                                             index * kSinePeriodSamples, (index + 1) * kSinePeriodSamples});
        }
        REQUIRE(workflow().beginOperation(ui::WorkerOperation::Analyze));
        workflow().completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt,
                                     std::move(candidates));
        panel().refreshView();
    }

    void allowRepeatedShapes()
    {
        auto selection = workflow().selectionSettings();
        selection.similarityLimit = 1.0f;
        REQUIRE(workflow().setSelectionSettings(selection));
        panel().refreshView();
    }

    void importSine(const int sampleRate = wfcttl::tests::kDefaultBufferSampleRate)
    {
        const auto source = dataRoot / "sine.wav";
        REQUIRE(wfcttl::tests::writeWavSamples(source, sampleRate,
                                               wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles)));
        workflow().importSources({source});
        panel().refreshView();
    }

    void analyzeAndWait() { pressAndWait(panel().detectView().analyzeButton()); }

    void chooseFolders()
    {
        REQUIRE(panel().setLibraryFolder(dataRoot / "library"));
        REQUIRE(panel().setExportFolder(dataRoot / "exports"));
    }

    void pressAndWait(juce::Button &button)
    {
        REQUIRE(button.onClick != nullptr);
        button.onClick();
        waitForWorker();
    }

    void waitForWorker()
    {
        const auto operationIdle = [this]() {
            const auto state = workflow().runtimeState();
            return state != ui::RuntimeState::Running && state != ui::RuntimeState::Canceling;
        };
        REQUIRE(dispatchUntil(operationIdle));
        panel().refreshView();
    }

    const juce::ScopedJuceInitialiser_GUI juceGui;
    const std::filesystem::path dataRoot;
    ui::AppEditor editor{david303ttl::wfcTTL::app::HostAudio::Offline, dataRoot};
};

[[nodiscard]] std::string focusedCycleLabel(const ui::WorkflowModel &workflow)
{
    return ui::WorkflowChainManager::makeCycleLabel(workflow.focusedCycleId());
}
[[nodiscard]] juce::Button &childButton(juce::Component &parent, const juce::String &text)
{
    for (auto *child : parent.getChildren())
    {
        if (auto *button = dynamic_cast<juce::Button *>(child); button != nullptr && button->getButtonText() == text)
        {
            return *button;
        }
    }
    FAIL("no button labelled " << text.toStdString());
    std::abort();
}

constexpr char kStoredGroup[] = "0123456789";
constexpr char kOtherGroup[] = "abcdef0123";

[[nodiscard]] std::vector<float> storedCycleSamples(const size_t index)
{
    return wfcttl::tests::makeSine(kStoredCycleLengths[index], 1);
}

[[nodiscard]] std::vector<float> otherGroupCycleSamples()
{
    std::vector<float> samples(kStoredCycleLengths.front());
    for (size_t index = 0; index < samples.size(); ++index)
    {
        samples[index] = index < samples.size() / 4U ? 0.8f : -0.25f;
    }
    return samples;
}

void seedScenarioLibrary(const std::filesystem::path &libraryRoot)
{
    pipeline::library::SaveCyclesRequest stored;
    stored.libraryRoot = libraryRoot;
    stored.groupId = kStoredGroup;
    stored.sourceFile = "stored_source.wav";
    stored.sampleRate = kRecentSampleRate;
    std::int64_t start = 0;
    for (size_t index = 0; index < kStoredCycleLengths.size(); ++index)
    {
        const auto length = static_cast<std::int64_t>(kStoredCycleLengths[index]);
        stored.cycles.push_back({static_cast<int>(index) + 1, start, start + length, 500.0f + static_cast<float>(index),
                                 110.0f, 0.5f, storedCycleSamples(index)});
        start += length;
    }
    const pipeline::CancellationToken cancellation;
    const auto storedResult = pipeline::library::saveCycles(stored, cancellation);
    REQUIRE(storedResult);
    REQUIRE(storedResult.value().savedCount == kStoredCycleCount);

    pipeline::library::SaveCyclesRequest other = stored;
    other.groupId = kOtherGroup;
    other.sourceFile = "other_source.wav";
    other.cycles = {{1, 0, kStoredCycleLengths.front(), 900.0f, 220.0f, 0.4f, otherGroupCycleSamples()}};
    REQUIRE(pipeline::library::saveCycles(other, cancellation));
}

[[nodiscard]] std::vector<float> expectedChainFrame(const ui::WorkflowModel &workflow, std::vector<float> samples)
{
    const auto config = workflow.createSettingsSnapshot().toPackagerConfig("unused", "unused");
    exporting::CycleInput cycle;
    cycle.samples = std::move(samples);
    const auto prepared = exporting::prepareFrame(cycle, config);
    REQUIRE(prepared);
    return prepared.value().samples;
}

void requireChainFrame(const std::vector<float> &chain, const int frame, const std::vector<float> &expected)
{
    constexpr float kInt16Step = 1.0f / 32767.0f;
    const auto offset = static_cast<size_t>(frame) * expected.size();
    REQUIRE(chain.size() >= offset + expected.size());
    for (size_t index = 0; index < expected.size(); ++index)
    {
        INFO("frame " << frame << " sample " << index);
        REQUIRE(std::abs(chain[offset + index] - expected[index]) <= 1.5f * kInt16Step);
    }
}

[[nodiscard]] int libraryRowOf(ui::MainPanel &panel, const std::string &key)
{
    const auto &keys = panel.libraryCycleStableKeysData();
    const auto found = std::find(keys.begin(), keys.end(), key);
    REQUIRE(found != keys.end());
    return static_cast<int>(std::distance(keys.begin(), found));
}

void setScenarioExportCount(ui::WorkflowModel &workflow)
{
    auto settings = workflow.selectionSettings();
    settings.targetCount = kStoredCycleCount;
    REQUIRE(workflow.setSelectionSettings(settings));
}

void addLibraryRows(PanelHarness &harness, const int first, const int last)
{
    auto &view = harness.panel().libraryView();
    auto &rows = view.libraryCyclesList();
    rows.deselectAllRows();
    rows.selectRangeOfRows(first, last);
    REQUIRE(rows.getSelectedRows().size() == last - first + 1);
    REQUIRE(view.addCycleButton().isEnabled());
    REQUIRE(view.addCycleButton().onClick);
    view.addCycleButton().onClick();
}

void correctDetectedCycle(ui::detect::DetectView &view, const int row, const std::vector<int> &boundaries)
{
    REQUIRE(view.onCycleSelected);
    REQUIRE(view.onBoundaryEditToggled);
    REQUIRE(view.onBoundariesChanged);
    REQUIRE(view.onBoundaryDragEnded);
    view.onCycleSelected(row);
    view.onBoundaryEditToggled(true);
    view.onBoundariesChanged(boundaries);
    view.onBoundaryDragEnded();
}
}

TEST_CASE("Library and chain workflows", "[ui][panel][library][collections][scenario][hybrid]")
{
    SECTION("Export chain select all deletes the selection as one undoable edit and the focused cycle follows the highlighted row")
    {
        PanelHarness harness("chain_edits");
        harness.seedChain();
        auto &view = harness.panel().libraryView();
        auto &workflow = harness.workflow();
        const auto original = workflow.chainCycleIds();
        REQUIRE(original.size() > 1);
        view.chainList().selectRow(0);
        REQUIRE(view.chainList().keyPressed(juce::KeyPress('a', juce::ModifierKeys::commandModifier, 0)));
        CHECK(view.chainList().getNumSelectedRows() == static_cast<int>(original.size()));
        CHECK_FALSE(view.moveUpButton().isEnabled());
        CHECK_FALSE(view.moveDownButton().isEnabled());
        REQUIRE(view.removeCycleButton().isEnabled());
        view.removeCycleButton().onClick();
        CHECK(workflow.chainCycleIds().empty());
        view.undoButton().onClick();
        CHECK(workflow.chainCycleIds() == original);

        view.chainList().selectRow(kSelectedChainRow);
        const auto moved = workflow.chainCycleIds().at(kSelectedChainRow);

        view.moveUpButton().onClick();
        CHECK(view.chainList().getSelectedRow() == kSelectedChainRow - 1);
        CHECK(focusedCycleLabel(workflow) == moved);

        view.moveDownButton().onClick();
        CHECK(view.chainList().getSelectedRow() == kSelectedChainRow);
        CHECK(focusedCycleLabel(workflow) == moved);

        const auto requireFocusOnHighlightedRow = [&]() {
            const auto row = view.chainList().getSelectedRow();
            REQUIRE(row >= 0);
            CHECK(focusedCycleLabel(workflow) == workflow.chainCycleIds().at(static_cast<size_t>(row)));
        };
        view.removeCycleButton().onClick();
        requireFocusOnHighlightedRow();
        view.undoButton().onClick();
        requireFocusOnHighlightedRow();
    }

    SECTION("Library selects every visible cycle, combines checked collections and saves the visible unique cycles")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("library_collections");
        seedScenarioLibrary(root / "library");
        PanelHarness harness(root);
        harness.chooseFolders();
        auto &panel = harness.panel();
        auto &view = panel.libraryView();
        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        REQUIRE(view.collections.getListBoxModel()->getNumRows() == 2);
        harness.editor.setSize(1112, 900);
        panel.refreshView();
        CHECK(view.collections.getHeight() > 0);
        CHECK(view.grid.getWidth() > 0);
        CHECK(view.saveView.getBounds().getRight() <= view.grid.getX());
        const auto total = panel.libraryCycleStableKeysData().size();
        REQUIRE(total == kStoredCycleLengths.size() + 1);

        const auto rowCount = static_cast<int>(total);
        REQUIRE(view.selectAll.onClick);
        view.selectAll.onClick();
        CHECK(view.libraryCyclesList().getNumSelectedRows() == rowCount);
        CHECK(harness.workflow().selectedCycleIds().size() == total);
        view.libraryCyclesList().deselectAllRows();
        REQUIRE(panel.handleKeyPress(juce::KeyPress('A', juce::ModifierKeys::ctrlModifier, 0)));
        CHECK(view.libraryCyclesList().getNumSelectedRows() == rowCount);
        view.libraryCyclesList().deselectAllRows();

        view.collections.getListBoxModel()->returnKeyPressed(0);
        CHECK(panel.libraryCycleStableKeysData().size() < total);
        view.collections.getListBoxModel()->returnKeyPressed(1);
        CHECK(panel.libraryCycleStableKeysData().size() == total);
        const auto waitForResults = [&] {
            REQUIRE(dispatchUntil([&view] { return !view.counts.getText().startsWith("Comparing"); }));
        };
        view.similarity.setValue(0.0, juce::sendNotificationSync);
        REQUIRE(view.resultMode.getSelectedId() == 2);
        waitForResults();
        REQUIRE(panel.libraryCycleStableKeysData().size() == 1);
        const auto retained = panel.libraryCycleStableKeysData().front();
        view.resultMode.setSelectedId(3, juce::sendNotificationSync);
        REQUIRE(panel.libraryCycleStableKeysData().size() == total - 1);
        view.resultMode.setSelectedId(2, juce::sendNotificationSync);
        view.grid.onCycleSelected(0);
        view.addCycleButton().onClick();
        REQUIRE(harness.workflow().chainCycleIds() == std::vector<std::string>{retained});
        view.collectionName.setText("Curated", juce::dontSendNotification);
        view.collectionName.onTextChange();
        REQUIRE(view.saveView.isEnabled());
        harness.pressAndWait(view.saveView);
        REQUIRE_FALSE(harness.workflow().lastError());
        REQUIRE(view.collections.getListBoxModel()->getNumRows() == 3);
        REQUIRE(panel.libraryCycleStableKeysData().size() == 1);
        const auto savedKey = panel.libraryCycleStableKeysData().front();
        REQUIRE(savedKey != retained);
        REQUIRE(view.collectionName.getText().isEmpty());
        REQUIRE(view.renameCollection.isEnabled());
        const auto savedGroup = savedKey.substr(0, savedKey.find('/'));
        int savedRow = -1;
        for (int row = 0; row < view.collections.getListBoxModel()->getNumRows(); ++row)
        {
            if (view.collections.getListBoxModel()->getTooltipForRow(row).contains("[" + savedGroup + "]"))
                savedRow = row;
        }
        REQUIRE(savedRow >= 0);
        view.collections.getListBoxModel()->returnKeyPressed(savedRow);
        CHECK(view.renameCollection.isEnabled());
        CHECK(view.deleteCollection.isEnabled());
        view.renameCollection.onClick();
        CHECK(view.collectionName.getHighlightedText() == "Curated");
        CHECK(view.renameCollection.getButtonText() == "Apply");
        CHECK(view.deleteCollection.getButtonText() == "Cancel");
        CHECK_FALSE(view.saveView.isEnabled());
        view.collectionName.setText("   ", juce::dontSendNotification);
        view.collectionName.onTextChange();
        CHECK_FALSE(view.renameCollection.isEnabled());
        view.collectionName.onEscapeKey();
        CHECK(view.collectionName.getText().isEmpty());
        CHECK(view.deleteCollection.getButtonText() == "Delete");
        view.renameCollection.onClick();
        REQUIRE(view.collectionName.getText() == "Curated");
        view.collectionName.setText("Final", juce::dontSendNotification);
        view.collectionName.onTextChange();
        view.collectionName.onReturnKey();
        CHECK(view.renameCollection.getButtonText() == "Rename");
        panel.refreshLibraryIndexData();
        panel.refreshView();
        const auto *entry = pipeline::findLibraryEntry(panel.libraryIndexData(), savedKey);
        REQUIRE(entry);
        CHECK(entry->collectionName == "Final");
        CHECK(panel.libraryCycleStableKeysData().size() == total + 1);
        CHECK(harness.workflow().chainCycleIds().front() == retained);
        view.libraryCyclesList().selectRow(libraryRowOf(panel, savedKey));
        view.sendToExportButton().onClick();
        CHECK(harness.workflow().currentTab() == ui::WorkflowTab::ChainExport);
        CHECK(harness.workflow().chainCycleIds() == std::vector<std::string>{retained});
        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::CycleLibrary));
        setScenarioExportCount(harness.workflow());
        panel.refreshView();
        view.similarity.setValue(1.0, juce::sendNotificationSync);
        waitForResults();
        REQUIRE(panel.libraryCycleStableKeysData().size() == total + 1);
        view.grid.onCycleSelected(libraryRowOf(panel, savedKey));
        view.addCycleButton().onClick();
        for (int id = 2; id <= 3; ++id)
        {
            view.grid.onCycleSelected(libraryRowOf(panel, std::string(kStoredGroup) + "/" + std::to_string(id)));
            view.addCycleButton().onClick();
        }
        REQUIRE(harness.workflow().chainCycleIds().size() == kStoredCycleLengths.size());
        view.sendToExportButton().onClick();
        harness.pressAndWait(panel.exportView().exportButton());
        REQUIRE_FALSE(harness.workflow().lastError());
        CHECK(std::filesystem::is_directory(panel.lastSuccessfulExportDirData() / "chains"));
    }

    SECTION("Current detection adds visible cycles and exports their audio")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("filtered_library_focus");
        seedScenarioLibrary(root / "library");
        PanelHarness harness(root);
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();
        harness.chooseFolders();
        auto exportSettings = workflow.exportSettings();
        exportSettings.ditherMode = exporting::DitherMode::None;
        REQUIRE(workflow.setExportSettings(exportSettings));
        setScenarioExportCount(workflow);
        harness.importSine(kRecentSampleRate);
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();
        REQUIRE(workflow.hasDetectionResults());
        REQUIRE(workflow.availableCycleIds().size() >= static_cast<size_t>(kStoredCycleCount));
        while (!workflow.chainCycleIds().empty())
            REQUIRE(workflow.deleteChainIndex(workflow.chainCycleIds().size() - 1));
        panel.refreshView();

        REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        auto &library = panel.libraryView();
        library.searchEditor().setText("no matching cycle", juce::dontSendNotification);
        REQUIRE(library.searchEditor().onTextChange);
        library.searchEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        workflow.setFocusedCycleId(0);
        panel.refreshView();
        CHECK_FALSE(library.addCycleButton().isEnabled());
        CHECK(workflow.chainCycleIds().empty());

        library.current.onClick();
        library.searchEditor().setText({}, juce::dontSendNotification);
        library.searchEditor().onTextChange();
        for (int row = 0; row < kStoredCycleCount; ++row)
        {
            const auto expected = workflow.getCycleId(row);
            library.grid.onCycleSelected(row);
            REQUIRE(library.addCycleButton().isEnabled());
            library.addCycleButton().onClick();
            REQUIRE(workflow.chainCycleIds().back() == expected);
        }
        library.allSaved.onClick();
        const auto sources = ui::helpers::DataHelpers::buildCycleSourceSnapshot(panel);
        REQUIRE(sources);
        REQUIRE(sources->items.size() >= static_cast<size_t>(kStoredCycleCount));
        const auto expectedFirst = expectedChainFrame(workflow, sources->items.front().samples);
        REQUIRE(workflow.selectTab(ui::WorkflowTab::ChainExport));
        panel.refreshView();
        harness.pressAndWait(panel.exportView().exportButton());
        REQUIRE_FALSE(workflow.lastError());
        const auto chainFile = std::filesystem::directory_iterator(panel.lastSuccessfulExportDirData() / "chains")->path();
        io::AudioFileLoader loader;
        const auto chain = loader.load(chainFile, io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
        REQUIRE(chain);
        requireChainFrame(chain.value().getMono().value(), 0, expectedFirst);

        REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        library.searchEditor().setText({}, juce::dontSendNotification);
        library.searchEditor().onTextChange();
        REQUIRE_FALSE(panel.libraryCycleStableKeysData().empty());
        const auto firstVisible = panel.libraryCycleStableKeysData().front();
        library.libraryCyclesList().deselectAllRows();
        REQUIRE(library.addCycleButton().isEnabled());
        library.addCycleButton().onClick();
        CHECK(workflow.chainCycleIds().back() == firstVisible);
    }

    SECTION("Library scenario reopens, searches and exports stored cycles")
    {
        constexpr char displayName[] = "Stored tone";
        const auto root = wfcttl::tests::uniqueTempRoot("library_scenario");
        seedScenarioLibrary(root / "library");
        const auto storedKey = std::string(kStoredGroup) + "/1";

        {
            PanelHarness firstSession(root);
            auto &panel = firstSession.panel();
            REQUIRE(panel.libraryCycleStableKeysData().empty());
            firstSession.chooseFolders();
            REQUIRE(firstSession.workflow().selectTab(ui::WorkflowTab::CycleLibrary));
            panel.refreshView();
            REQUIRE(panel.libraryCycleStableKeysData().size() == kStoredCycleLengths.size() + 1U);
            auto &view = panel.libraryView();
            view.libraryCyclesList().selectRow(libraryRowOf(panel, storedKey));
            view.displayNameEditor().setText(displayName, juce::dontSendNotification);
            view.tagsEditor().setText("tone, keep", juce::dontSendNotification);
            REQUIRE(view.saveMetadataButton().onClick);
            view.saveMetadataButton().onClick();
            view.libraryCyclesList().selectRow(libraryRowOf(panel, storedKey));
            view.libraryCyclesList().selectRow(libraryRowOf(panel, std::string(kOtherGroup) + "/1"), false, false);
            view.displayNameEditor().setText("Batch", juce::dontSendNotification);
            REQUIRE(view.bulkRenameButton().onClick);
            view.bulkRenameButton().onClick();
            view.tagFilterEditor().setText("KEEP", juce::dontSendNotification);
            view.f0FilterEditor().setText("110:110", juce::dontSendNotification);
            view.centroidFilterEditor().setText("500:500", juce::dontSendNotification);
            view.rmsFilterEditor().setText("0.5:0.5", juce::dontSendNotification);
            view.tagFilterEditor().onTextChange();
            REQUIRE(panel.libraryCycleStableKeysData() == std::vector<std::string>{storedKey});
            view.presetNameEditor().setText("Filtered", juce::dontSendNotification);
            view.saveFilterPresetButton().onClick();
            auto &templateEditor = panel.exportView().cycleFilenameTemplateEditor();
            templateEditor.setText("{export}_{group}{id}", juce::dontSendNotification);
            templateEditor.onTextChange();
            templateEditor.onFocusLost();
        }

        PanelHarness reopened(root);
        auto &workflow = reopened.workflow();
        auto &panel = reopened.panel();
        REQUIRE(panel.libraryFolder() == root / "library");
        REQUIRE(panel.exportFolder() == root / "exports");
        setScenarioExportCount(workflow);
        REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        auto &view = panel.libraryView();
        REQUIRE(workflow.exportSettings().cycleFilenameTemplate == "{export}_{group}{id}");
        view.applyFilterPresetButton().onClick();
        REQUIRE(panel.libraryCycleStableKeysData() == std::vector<std::string>{storedKey});
        REQUIRE(view.f0FilterEditor().getText() == "110:110");
        view.f0FilterEditor().setText("111:", juce::dontSendNotification);
        view.f0FilterEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        view.f0FilterEditor().setText("110:110", juce::dontSendNotification);
        view.centroidFilterEditor().setText(":499", juce::dontSendNotification);
        view.centroidFilterEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        view.centroidFilterEditor().setText("500:500", juce::dontSendNotification);
        view.rmsFilterEditor().setText("0.6:", juce::dontSendNotification);
        view.rmsFilterEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        view.rmsFilterEditor().setText("0.5:0.5", juce::dontSendNotification);
        view.tagFilterEditor().setText("missing", juce::dontSendNotification);
        view.tagFilterEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        view.tagFilterEditor().setText("KEEP", juce::dontSendNotification);
        view.f0FilterEditor().setText("bad", juce::dontSendNotification);
        view.f0FilterEditor().onTextChange();
        REQUIRE(panel.libraryCycleStableKeysData().empty());
        view.tagFilterEditor().setText({}, juce::dontSendNotification);
        view.f0FilterEditor().setText({}, juce::dontSendNotification);
        view.centroidFilterEditor().setText({}, juce::dontSendNotification);
        view.rmsFilterEditor().setText({}, juce::dontSendNotification);
        view.tagFilterEditor().onTextChange();
        const auto search = [&](const juce::String &query) {
            view.searchEditor().setText(query, juce::dontSendNotification);
            REQUIRE(view.searchEditor().onTextChange);
            view.searchEditor().onTextChange();
        };
        const auto *stored = pipeline::findLibraryEntry(panel.libraryIndexData(), storedKey);
        REQUIRE(stored != nullptr);
        REQUIRE(stored->displayName.find("Batch ") == 0);
        REQUIRE(stored->tags == std::vector<std::string>{"tone", "keep"});
        const auto *otherRenamed = pipeline::findLibraryEntry(panel.libraryIndexData(), std::string(kOtherGroup) + "/1");
        REQUIRE(otherRenamed != nullptr);
        CHECK(stored->displayName != otherRenamed->displayName);
        CHECK(otherRenamed->displayName.find("Batch ") == 0);
        search("KeEp");
        REQUIRE(panel.libraryCycleStableKeysData() == std::vector<std::string>{storedKey});
        view.libraryCyclesList().selectRow(0);
        std::vector<float> previewSamples;
        int previewRate = 0;
        std::filesystem::path previewPath;
        REQUIRE(ui::helpers::DataHelpers::resolveFocusedLibraryCycleSamples(panel, previewSamples, previewRate, previewPath));
        CHECK(previewPath == stored->wavPath);
        CHECK(previewRate == kRecentSampleRate);
        CHECK(previewSamples == storedCycleSamples(0));
        search({});

        REQUIRE(workflow.activeSource().empty());
        for (int id = 1; id <= kStoredCycleCount; ++id)
        {
            view.libraryCyclesList().selectRow(libraryRowOf(panel, std::string(kStoredGroup) + "/" + std::to_string(id)),
                                               false, id == 1);
        }
        REQUIRE(view.addCycleButton().onClick);
        view.addCycleButton().onClick();
        REQUIRE(workflow.chainCycleIds().size() == kStoredCycleLengths.size());
        view.chainList().selectRow(0);
        REQUIRE(workflow.selectTab(ui::WorkflowTab::ChainExport));
        panel.refreshView();
        const auto &chainView = panel.exportView().frameView();
        const auto frameLength = workflow.exportSettings().frameLength;
        CHECK(chainView.sampleCount() == kStoredCycleCount * frameLength);
        CHECK(chainView.boundaries().size() == static_cast<size_t>(kStoredCycleCount + 1));
        CHECK(chainView.boundaries().back() == kStoredCycleCount * frameLength);
        CHECK(panel.exportView().chainSelector().getNumItems() == 1);
        CHECK(panel.exportView().frameViewCaption().getText().startsWith("As exported: " +
                                                                        juce::String(kStoredCycleCount) + " cycles"));
        auto &previewButton = panel.exportView().previewButton();
        REQUIRE(previewButton.isEnabled());
        REQUIRE(previewButton.onClick);
        previewButton.onClick();
        CHECK(workflow.preview().active);
        CHECK(panel.focusedLibraryStableKeyData() == workflow.chainCycleIds().front());
        previewButton.onClick();
        CHECK_FALSE(workflow.preview().active);
        auto &targetToggle = panel.exportView().targetLengthCyclesToggle();
        targetToggle.setToggleState(true, juce::dontSendNotification);
        targetToggle.onClick();
        auto &exportButton = panel.exportView().exportButton();
        REQUIRE(exportButton.isEnabled());
        reopened.pressAndWait(exportButton);
        REQUIRE_FALSE(workflow.lastError());

        const auto exportDir = panel.lastSuccessfulExportDirData();
        REQUIRE(exportDir.parent_path() == root / "exports");
        const auto manifest = wfcttl::tests::readTextFile(exportDir / "export.json");
        REQUIRE(std::filesystem::exists(exportDir / "cycles" / "len367" /
                                        (exportDir.filename().string() + "_0123456789_000001.wav")));
        for (int id = 1; id <= kStoredCycleCount; ++id)
        {
            CHECK(manifest.find("\"library_key\": \"" + std::string(kStoredGroup) + "/" + std::to_string(id) + "\"") !=
                  std::string::npos);
        }
        io::AudioFileLoader loader;
        auto chainFile = std::filesystem::directory_iterator(exportDir / "chains");
        REQUIRE(chainFile != std::filesystem::directory_iterator{});
        const auto chain = loader.load(chainFile->path(), io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
        REQUIRE(chain);
        CHECK(chain.value().numFrames() == kStoredCycleCount * workflow.exportSettings().frameLength);
        CHECK(++chainFile == std::filesystem::directory_iterator{});
        CHECK_FALSE(std::filesystem::exists(root / "sessions"));
    }

    SECTION("Hybrid scenario mixes cycles that share an id and saves the corrected analysis")
    {
        constexpr int firstCandidate = 0;
        constexpr int boundaryShift = 8;
        const auto root = wfcttl::tests::uniqueTempRoot("hybrid_scenario");
        seedScenarioLibrary(root / "library");
        PanelHarness harness(root);
        harness.chooseFolders();
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();
        auto exportSettings = workflow.exportSettings();
        exportSettings.ditherMode = exporting::DitherMode::None;
        REQUIRE(workflow.setExportSettings(exportSettings));

        const auto source = root / "current_source.wav";
        const auto sourceSamples = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        REQUIRE(wfcttl::tests::writeWavSamples(source, kRecentSampleRate, sourceSamples));
        workflow.importSources({source});
        panel.refreshView();
        const auto &importFrame = panel.importView().importFrameView();
        REQUIRE(dispatchUntil([&importFrame] { return importFrame.sampleCount() != 0; }));
        REQUIRE(importFrame.sampleCount() == static_cast<int>(sourceSamples.size()));
        REQUIRE(workflow.setAnalysisRegion({kRegionStart, kRegionEnd, true}, static_cast<int>(sourceSamples.size())));
        setScenarioExportCount(workflow);
        panel.refreshView();
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();
        INFO(workflow.status().detectGuidance);
        REQUIRE(workflow.hasDetectionResults());
        REQUIRE(workflow.chainCycleIds().empty());
        const auto detected = workflow.getCycleBoundaries(firstCandidate);
        REQUIRE(detected.size() == 2);
        REQUIRE(detected[1] - detected[0] > boundaryShift);
        const std::vector<int> corrected{detected[0] + boundaryShift, detected[1]};
        correctDetectedCycle(panel.detectView(), firstCandidate, corrected);
        REQUIRE(workflow.getCycleBoundaries(firstCandidate) == corrected);

        const auto analysisCycle = workflow.getCycleId(firstCandidate);
        REQUIRE(analysisCycle == "Cycle 1");
        REQUIRE(workflow.addCycleToChain(analysisCycle));
        REQUIRE(workflow.addCycleToChain(workflow.getCycleId(firstCandidate + 1)));
        REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        const auto storedKey = std::string(kStoredGroup) + "/1";
        const auto otherKey = std::string(kOtherGroup) + "/1";
        const auto storedRow = libraryRowOf(panel, storedKey);
        addLibraryRows(harness, storedRow, storedRow);
        const auto otherRow = libraryRowOf(panel, otherKey);
        addLibraryRows(harness, otherRow, otherRow);
        REQUIRE(workflow.chainCycleIds().size() == kStoredCycleLengths.size());
        REQUIRE(workflow.chainCycleIds()[0] == analysisCycle);
        REQUIRE(workflow.chainCycleIds()[2] == storedKey);
        REQUIRE(workflow.chainCycleIds()[3] == otherKey);

        const auto inputs = ui::helpers::DataHelpers::buildCycleSourceSnapshot(panel);
        REQUIRE(inputs);
        REQUIRE_FALSE(inputs->items.empty());
        CHECK(inputs->items.front().stableKey == analysisCycle);
        CHECK(inputs->items.front().sourceStartSample == kRegionStart + corrected[0]);
        CHECK(inputs->items.front().sourceEndSample == kRegionStart + corrected[1]);
        const auto currentCache = panel.currentAnalysisCache();
        REQUIRE(currentCache);
        const auto correctedSamples = dsp::extractLoop(*currentCache->overview->samples(), corrected[0], corrected[1]);
        CHECK(inputs->items.front().samples == correctedSamples);
        CHECK(inputs->items.front().featuresNeedRefresh);

        REQUIRE(workflow.selectTab(ui::WorkflowTab::ChainExport));
        panel.refreshView();
        auto &exportButton = panel.exportView().exportButton();
        REQUIRE(exportButton.isEnabled());
        harness.pressAndWait(exportButton);
        REQUIRE_FALSE(workflow.lastError());
        const auto exportDir = panel.lastSuccessfulExportDirData();
        REQUIRE(exportDir.parent_path() == root / "exports");

        io::AudioFileLoader loader;
        const auto chainFile = std::filesystem::directory_iterator(exportDir / "chains")->path();
        const auto chain = loader.load(chainFile, io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
        REQUIRE(chain);
        const auto chainSamples = chain.value().getMono().value();
        requireChainFrame(chainSamples, 0, expectedChainFrame(workflow, correctedSamples));
        requireChainFrame(chainSamples, 2, expectedChainFrame(workflow, storedCycleSamples(0)));
        requireChainFrame(chainSamples, 3, expectedChainFrame(workflow, otherGroupCycleSamples()));
        const auto manifest = wfcttl::tests::readTextFile(exportDir / "export.json");
        CHECK(manifest.find("\"library_key\": \"" + storedKey + "\"") != std::string::npos);
        CHECK(manifest.find("\"library_key\": \"" + otherKey + "\"") != std::string::npos);

        std::filesystem::remove(pipeline::findLibraryEntry(panel.libraryIndexData(), otherKey)->wavPath);
        harness.pressAndWait(exportButton);
        REQUIRE(workflow.lastError());
        CHECK(workflow.lastErrorDetail().find(otherKey) != std::string::npos);
        workflow.dismissError();

        REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));
        panel.refreshView();
        auto &saveCycles = panel.libraryView().saveCyclesButton();
        REQUIRE(saveCycles.isEnabled());
        const auto entriesBefore = panel.libraryIndexData().entries.size();
        harness.pressAndWait(saveCycles);
        REQUIRE_FALSE(workflow.lastError());
        const auto savedCount = panel.libraryIndexData().entries.size() - entriesBefore;
        REQUIRE(savedCount == workflow.availableCycleIds().size());
        const auto savedGroup = std::find_if(panel.libraryIndexData().entries.begin(), panel.libraryIndexData().entries.end(),
                                             [](const auto &entry) {
                                                 return entry.groupId != kStoredGroup && entry.groupId != kOtherGroup;
                                             });
        REQUIRE(savedGroup != panel.libraryIndexData().entries.end());
        const auto *savedCorrected = pipeline::findLibraryEntry(panel.libraryIndexData(), savedGroup->groupId + "/1");
        REQUIRE(savedCorrected != nullptr);
        CHECK(savedCorrected->sourceStartSample == kRegionStart + corrected[0]);
        CHECK(savedCorrected->sourceEndSample == kRegionStart + corrected[1]);
        const auto savedWav = loader.load(savedCorrected->wavPath, io::DecodePolicy::importFullFile(david303ttl::wfcTTL::core::constants::kDefaultSampleRate));
        REQUIRE(savedWav);
        CHECK(savedWav.value().getMono().value() == correctedSamples);

        harness.pressAndWait(saveCycles);
        REQUIRE_FALSE(workflow.lastError());
        CHECK(panel.libraryIndexData().entries.size() == entriesBefore + savedCount);
        const auto rescanned = pipeline::LibraryIndexer{}.refresh(root / "library");
        REQUIRE(rescanned);
        CHECK(rescanned.value().entries.size() == entriesBefore + savedCount);
    }
}

namespace {
int presetItemId(juce::ComboBox &box, const juce::String &name)
{
    for (int index = 0; index < box.getNumItems(); ++index)
    {
        if (box.getItemText(index) == name)
        {
            return box.getItemId(index);
        }
    }
    return 0;
}

void requireComboItem(const juce::ComboBox &comboBox, const int itemId)
{
    const auto index = comboBox.indexOfItemId(itemId);
    REQUIRE(index != -1);
    REQUIRE(comboBox.getItemId(index) == itemId);
}

void requireComboItems(const juce::ComboBox &comboBox, std::initializer_list<int> itemIds, const int selectedItemId)
{
    for (const auto itemId : itemIds)
    {
        requireComboItem(comboBox, itemId);
    }
    REQUIRE(comboBox.getSelectedId() == selectedItemId);
}

template <typename Value, typename Getter>
void requireUserSelection(juce::ComboBox &comboBox, const int itemId, const Value expected, Getter &&getter)
{
    REQUIRE(comboBox.indexOfItemId(itemId) != -1);
    comboBox.setSelectedId(itemId, juce::sendNotificationSync);
    REQUIRE(comboBox.getSelectedId() == itemId);
    REQUIRE(getter() == expected);
}
}

TEST_CASE("Detect presets and advanced settings", "[ui][panel][preset][detect]")
{
    SECTION("Detect combo boxes and presets mirror the workflow settings, and presets are saved, applied, reset, duplicated, renamed and deleted")
    {
        PanelHarness harness("detect_presets");
        auto &workflow = harness.workflow();
        auto &panel = harness.panel();
        auto &view = panel.detectView();
        auto &box = view.runtimePresetBox();
        view.detectTierAdvancedButton().onClick();
        const auto builtInCount = box.getNumItems();
        CHECK(builtInCount == 5);
        CHECK(box.getText() == "Analysis");
        CHECK(view.presetStateLabel().getText() == "Preset: Analysis");
        for (const auto *name : {"Analysis", "SCW Library", "All SCW", "Fast", "Relaxed"})
        {
            CHECK(presetItemId(box, name) > 0);
        }
        requireComboItems(view.detectModeBox(),
                          {panel_ids::kDetectModeAnalysisItemId, panel_ids::kDetectModeScwLibraryItemId,
                           panel_ids::kDetectModeAllScwItemId},
                          panel_ids::kDetectModeAnalysisItemId);
        requireComboItems(view.detectZcModeBox(),
                          {panel_ids::kDetectionZcModeAutoItemId, panel_ids::kDetectionZcModePosItemId,
                           panel_ids::kDetectionZcModeNegItemId},
                          panel_ids::kDetectionZcModeAutoItemId);
        requireComboItems(view.selectionStrategyBox(),
                          {panel_ids::kSelectionStrategyThresholdUniqueItemId, panel_ids::kSelectionStrategyMaxMinItemId},
                          panel_ids::kSelectionStrategyThresholdUniqueItemId);
        requireComboItems(view.selectionBalanceByBox(),
                          {panel_ids::kSelectionBalanceBySpectralCentroidItemId, panel_ids::kSelectionBalanceByF0ItemId,
                           panel_ids::kSelectionBalanceByOddEvenItemId, panel_ids::kSelectionBalanceByHybridItemId},
                          panel_ids::kSelectionBalanceBySpectralCentroidItemId);
        REQUIRE(view.detectStatus().getWidth() > 0);
        REQUIRE(view.detectConsensusThresholdSlider().getTooltip().contains("pitch detectors must agree"));
        auto settings = workflow.detectionSettings();
        const auto defaultMinLength = settings.minCycleLength;
        settings.minCycleLength = kPresetMinCycleLength;
        REQUIRE(workflow.setDetectionSettings(settings));

        box.setText("mine", juce::sendNotificationSync);
        view.saveRuntimePresetButton().onClick();
        CHECK(box.getNumItems() == builtInCount + 1);
        CHECK(box.getText() == "mine");
        CHECK(view.operationStatusLabel().getText() == "Preset saved");
        CHECK(view.operationStatusLabel().isVisible());
        CHECK(view.operationStatusLabel().getHeight() > 0);

        settings.minCycleLength = defaultMinLength;
        REQUIRE(workflow.setDetectionSettings(settings));
        view.applyRuntimePresetButton().onClick();
        CHECK(workflow.detectionSettings().minCycleLength == kPresetMinCycleLength);

        view.deleteRuntimePresetButton().onClick();
        CHECK(box.getNumItems() == builtInCount);
        CHECK(view.operationStatusLabel().getText() == "Preset deleted");

        panel.refreshView();

        auto &spectral = view.detectEnableSpectralToggle();
        REQUIRE_FALSE(spectral.isVisible());

        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).setToggleState(true, juce::dontSendNotification);
        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).onClick();
        panel.refreshView();
        REQUIRE(spectral.isVisible());
        REQUIRE_FALSE(spectral.getBounds().isEmpty());

        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).setToggleState(false, juce::dontSendNotification);
        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).onClick();
        panel.refreshView();
        CHECK_FALSE(spectral.isVisible());
        CHECK(spectral.getBounds().isEmpty());

        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionRobustness).setToggleState(false, juce::dontSendNotification);
        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionRobustness).onClick();
        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).setToggleState(true, juce::dontSendNotification);
        view.sectionButton(david303ttl::wfcTTL::ui::detect::detail::kSectionLimits).onClick();
        panel.refreshView();
        CHECK(spectral.isVisible());
        CHECK_FALSE(spectral.getBounds().isEmpty());

        box.setSelectedId(presetItemId(box, "SCW Library"), juce::sendNotificationSync);
        view.applyRuntimePresetButton().onClick();
        CHECK(view.presetStateLabel().getText() == "Preset: SCW Library");
        CHECK(workflow.detectionSettings().mode == detection::Mode::ScwLibrary);
        CHECK_FALSE(view.resetRuntimePresetButton().isEnabled());

        settings = workflow.detectionSettings();
        const auto appliedMinLength = settings.minCycleLength;
        settings.minCycleLength = kPresetMinCycleLength;
        REQUIRE(workflow.setDetectionSettings(settings));
        harness.panel().refreshView();
        CHECK(view.presetStateLabel().getText() == "Preset: SCW Library (modified)");
        CHECK(view.resetRuntimePresetButton().isEnabled());

        view.resetRuntimePresetButton().onClick();
        CHECK(workflow.detectionSettings().minCycleLength == appliedMinLength);
        CHECK(view.presetStateLabel().getText() == "Preset: SCW Library");
        CHECK_FALSE(view.resetRuntimePresetButton().isEnabled());

        settings = workflow.detectionSettings();
        settings.minCycleLength = kPresetMinCycleLength;
        REQUIRE(workflow.setDetectionSettings(settings));
        harness.panel().refreshView();
        box.setSelectedId(presetItemId(box, "Fast"), juce::sendNotificationSync);
        view.applyRuntimePresetButton().onClick();
        CHECK(view.presetStateLabel().getText() == "Preset: Fast");

        box.setSelectedId(presetItemId(box, "Relaxed"), juce::sendNotificationSync);
        box.setText("analysis", juce::sendNotificationSync);
        view.duplicateRuntimePresetButton().onClick();
        CHECK(view.operationStatusLabel().getText() == "\"Analysis\" is a built-in preset name");
        CHECK(box.getNumItems() == builtInCount);

        box.setSelectedId(presetItemId(box, "Relaxed"), juce::sendNotificationSync);
        box.setText("My Copy", juce::sendNotificationSync);
        view.duplicateRuntimePresetButton().onClick();
        CHECK(view.operationStatusLabel().getText() == "Preset duplicated");
        CHECK(box.getNumItems() == builtInCount + 1);
        CHECK(box.getText() == "My Copy");

        box.setText(" my copy ", juce::sendNotificationSync);
        view.duplicateRuntimePresetButton().onClick();
        CHECK(view.operationStatusLabel().getText() == "A preset named \"my copy\" already exists");
        CHECK(box.getNumItems() == builtInCount + 1);

        box.setText("Renamed", juce::sendNotificationSync);
        view.renameRuntimePresetButton().onClick();
        CHECK(view.operationStatusLabel().getText() == "Preset renamed");
        CHECK(box.getNumItems() == builtInCount + 1);
        CHECK(presetItemId(box, "Renamed") > 0);
        CHECK(presetItemId(box, "My Copy") == 0);

        box.setSelectedId(presetItemId(box, "Fast"), juce::sendNotificationSync);
        box.setText("whatever", juce::sendNotificationSync);
        view.renameRuntimePresetButton().onClick();
        CHECK(view.operationStatusLabel().getText() == "Built-in presets cannot be renamed");

        auto detectionSettings = workflow.detectionSettings();
        detectionSettings.mode = detection::Mode::AllScw;
        detectionSettings.zcMode = detection::ZeroCrossingMode::Neg;
        REQUIRE(workflow.setDetectionSettings(detectionSettings));
        auto selectionSettings = workflow.selectionSettings();
        selectionSettings.strategy = selection::Strategy::MaxMin;
        selectionSettings.balanceBy = selection::BalanceAxis::Hybrid;
        REQUIRE(workflow.setSelectionSettings(selectionSettings));
        panel.refreshView();
        requireComboItem(view.detectModeBox(), panel_ids::kDetectModeAllScwItemId);
        requireComboItem(view.detectZcModeBox(), panel_ids::kDetectionZcModeNegItemId);
        requireComboItem(view.selectionStrategyBox(), panel_ids::kSelectionStrategyMaxMinItemId);
        requireComboItem(view.selectionBalanceByBox(), panel_ids::kSelectionBalanceByHybridItemId);
        REQUIRE(view.detectModeBox().getSelectedId() == panel_ids::kDetectModeAllScwItemId);
        REQUIRE(view.detectZcModeBox().getSelectedId() == panel_ids::kDetectionZcModeNegItemId);
        REQUIRE(view.selectionStrategyBox().getSelectedId() == panel_ids::kSelectionStrategyMaxMinItemId);
        REQUIRE(view.selectionBalanceByBox().getSelectedId() == panel_ids::kSelectionBalanceByHybridItemId);

        requireUserSelection(view.detectModeBox(), panel_ids::kDetectModeScwLibraryItemId, detection::Mode::ScwLibrary,
                             [&workflow] { return workflow.detectionSettings().mode; });
        requireUserSelection(view.detectZcModeBox(), panel_ids::kDetectionZcModePosItemId,
                             detection::ZeroCrossingMode::Pos, [&workflow] { return workflow.detectionSettings().zcMode; });
        requireUserSelection(view.selectionStrategyBox(), panel_ids::kSelectionStrategyThresholdUniqueItemId,
                             selection::Strategy::ThresholdUnique,
                             [&workflow] { return workflow.selectionSettings().strategy; });
        requireUserSelection(view.selectionBalanceByBox(), panel_ids::kSelectionBalanceBySpectralCentroidItemId,
                             selection::BalanceAxis::SpectralCentroid,
                             [&workflow] { return workflow.selectionSettings().balanceBy; });
        panel.refreshView();
        requireComboItem(view.detectModeBox(), panel_ids::kDetectModeScwLibraryItemId);
        CHECK(view.detectModeBox().getSelectedId() == panel_ids::kDetectModeScwLibraryItemId);
        CHECK(view.detectZcModeBox().getSelectedId() == panel_ids::kDetectionZcModePosItemId);
        CHECK(view.selectionStrategyBox().getSelectedId() == panel_ids::kSelectionStrategyThresholdUniqueItemId);
        CHECK(view.selectionBalanceByBox().getSelectedId() == panel_ids::kSelectionBalanceBySpectralCentroidItemId);
    }
}

TEST_CASE("Export tab", "[ui][panel][export][unbounded][pick][preview]")
{
    SECTION("A 44.1 kHz export is tuned, survives applying a preset and is restored on restart")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("export_rate");
        constexpr auto kRate = core::constants::kExportSampleRate44k1;
        constexpr auto kFrameLength = core::constants::kFrameLenC3At44k1;
        {
            PanelHarness harness(root);
            auto &workflow = harness.workflow();
            auto &view = harness.panel().exportView();

            view.sampleRateBox().setSelectedId(kRate, juce::sendNotificationSync);
            CHECK(view.frameLengthBox().getText() == "337 (C3)");

            auto &detect = harness.panel().detectView();
            detect.detectTierAdvancedButton().onClick();
            detect.applyRuntimePresetButton().onClick();
            CHECK(workflow.exportSettings().sampleRate == kRate);
            CHECK(workflow.exportSettings().frameLength == kFrameLength);
            CHECK(detect.presetStateLabel().getText() == "Preset: Analysis");

            harness.importSine();
            view.targetFrameBox().setSelectedId(kCyclesPerChain, juce::sendNotificationSync);
            harness.allowRepeatedShapes();
            harness.analyzeAndWait();
            harness.pressAndWait(detect.autoPickButton());
            const auto expectedChains = workflow.effectiveChainMultiplier();
            harness.chooseFolders();
            harness.pressAndWait(view.exportButton());
            REQUIRE_FALSE(workflow.lastError());

            int exportedChains = 0;
            juce::WavAudioFormat wavFormat;
            for (const auto &entry : std::filesystem::recursive_directory_iterator(root / "exports"))
            {
                if (entry.path().parent_path().filename() != "chains" || entry.path().extension() != ".wav")
                {
                    continue;
                }

                ++exportedChains;
                CHECK(entry.path().filename().string().starts_with("c3_"));
                const auto wavFile = ui::helpers::juceFileFromPath(entry.path());
                const std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(wavFile.createInputStream().release(), true));
                REQUIRE(reader != nullptr);
                CHECK(reader->sampleRate == static_cast<double>(kRate));
                REQUIRE(reader->lengthInSamples == kCyclesPerChain * kFrameLength);

                juce::AudioBuffer<float> frame(1, kFrameLength);
                REQUIRE(reader->read(&frame, 0, kFrameLength, 0, true, false));
                const auto *samples = frame.getReadPointer(0);
                int risingCrossings = 0;
                for (int index = 0; index < kFrameLength; ++index)
                {
                    risingCrossings += samples[index] < 0.0f && samples[(index + 1) % kFrameLength] >= 0.0f ? 1 : 0;
                }
                CHECK(risingCrossings == 1);
            }
            CHECK(exportedChains == expectedChains);
        }

        REQUIRE(std::filesystem::is_regular_file(root / "settings.json"));
        PanelHarness reopened(root);
        CHECK(reopened.workflow().exportSettings().sampleRate == kRate);
        CHECK(reopened.workflow().exportSettings().frameLength == kFrameLength);
    }

    SECTION("Export tiers lay out their controls and the notes hide details and collapse repeated warnings")
    {
        PanelHarness harness("export_notes");
        harness.seedChain();
        auto &view = harness.panel().exportView();
        REQUIRE(view.getHeight() > 0);

        view.tierAdvancedButton().onClick();
        CHECK(view.ditherModeBox().isVisible());
        CHECK(view.ditherModeBox().getHeight() > 0);
        CHECK(view.numBinsBox().getHeight() > 0);

        view.tierBasicButton().onClick();
        CHECK_FALSE(view.ditherModeBox().isVisible());
        CHECK(view.sharedSettingsHintLabel().getHeight() > 0);

        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::ChainExport));
        harness.panel().refreshView();
        auto text = view.diagnosticsView().getText();
        CHECK_FALSE(text.contains("Preview gain:"));
        CHECK_FALSE(text.contains(juce::String(harness.workflow().status().detailLine)));

        view.detailsToggle().setToggleState(true, juce::dontSendNotification);
        view.detailsToggle().onClick();
        text = view.diagnosticsView().getText();
        CHECK(text.contains("Technical details:"));
        CHECK(text.contains("Preview gain:"));

        harness.workflow().importSources({harness.dataRoot / "rejected.txt"});
        harness.workflow().dismissError();
        harness.workflow().importSources({harness.dataRoot / "rejected.txt"});
        harness.workflow().dismissError();
        harness.panel().refreshView();
        text = view.diagnosticsView().getText();
        CHECK(text.contains("Warnings:"));
        CHECK(text.contains("Unsupported file extension was rejected during import. (x2)"));
    }

    SECTION("Detected cycles can be exported as several chains")
    {
        PanelHarness harness("chain_sets");
        harness.allowRepeatedShapes();
        harness.importSine();
        auto &view = harness.panel().exportView();
        view.targetFrameBox().setSelectedId(kCyclesPerChain, juce::sendNotificationSync);
        REQUIRE(harness.workflow().selectionSettings().targetCount == kCyclesPerChain);
        harness.analyzeAndWait();
        harness.pressAndWait(harness.panel().detectView().autoPickButton());
        const auto expectedChains = harness.workflow().effectiveChainMultiplier();
        REQUIRE(expectedChains > 1);

        auto &frameLengthBox = view.frameLengthBox();
        constexpr std::array expectedLengths{128, 256, 367, 512, 734, 1024, 2048};
        REQUIRE(frameLengthBox.getNumItems() == static_cast<int>(expectedLengths.size()));
        for (size_t i = 0; i < expectedLengths.size(); ++i)
        {
            CHECK(frameLengthBox.getItemId(static_cast<int>(i)) == expectedLengths[i]);
        }
        frameLengthBox.setSelectedId(kBankFrameLength, juce::sendNotificationSync);
        REQUIRE(harness.workflow().exportSettings().frameLength == kBankFrameLength);

        CHECK(view.sharedSettingsHintLabel().getText().startsWith(juce::String(expectedChains) + " chains of "));

        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::ChainExport));
        harness.panel().refreshView();
        auto &chainSelector = view.chainSelector();
        REQUIRE(chainSelector.getNumItems() == expectedChains);
        CHECK(chainSelector.isEnabled());
        CHECK(view.frameView().sampleCount() == kCyclesPerChain * kBankFrameLength);
        chainSelector.setSelectedId(expectedChains, juce::sendNotificationSync);
        CHECK(view.frameView().sampleCount() == 0);
        CHECK(view.frameViewCaption().getText() == "Picked from the remaining detected cycles when you export.");
        chainSelector.setSelectedId(1, juce::sendNotificationSync);
        CHECK(view.frameView().sampleCount() == kCyclesPerChain * kBankFrameLength);
        const auto firstChain = view.frameView().sampleSnapshot();

        auto &chainModel = harness.workflow();
        for (const auto &cycleId : chainModel.availableCycleIds())
        {
            if (static_cast<int>(chainModel.chainCycleIds().size()) >= 2 * kCyclesPerChain)
                break;
            const auto &chain = chainModel.chainCycleIds();
            if (std::find(chain.begin(), chain.end(), cycleId) == chain.end())
                REQUIRE(chainModel.addCycleToChain(cycleId));
        }
        REQUIRE(static_cast<int>(chainModel.chainCycleIds().size()) == 2 * kCyclesPerChain);
        harness.panel().refreshView();
        chainSelector.setSelectedId(2, juce::sendNotificationSync);
        CHECK(view.frameView().sampleCount() == kCyclesPerChain * kBankFrameLength);
        CHECK(view.frameViewCaption().getText().startsWith("As exported: "));
        CHECK(*view.frameView().sampleSnapshot() != *firstChain);
        chainSelector.setSelectedId(1, juce::sendNotificationSync);

        harness.chooseFolders();
        harness.pressAndWait(view.exportButton());
        REQUIRE(harness.workflow().runtimeState() == ui::RuntimeState::Idle);
        REQUIRE_FALSE(harness.workflow().lastError());

        int exportedChains = 0;
        juce::WavAudioFormat wavFormat;
        for (const auto &entry : std::filesystem::recursive_directory_iterator(harness.dataRoot / "exports"))
        {
            if (entry.path().parent_path().filename() != "chains" || entry.path().extension() != ".wav")
            {
                continue;
            }

            ++exportedChains;
            CHECK(entry.path().filename().string().starts_with("len512_16_"));
            const auto wavFile = ui::helpers::juceFileFromPath(entry.path());
            const std::unique_ptr<juce::AudioFormatReader> reader(
                wavFormat.createReaderFor(wavFile.createInputStream().release(), true));
            REQUIRE(reader != nullptr);
            CHECK(reader->lengthInSamples == kCyclesPerChain * kBankFrameLength);
        }
        CHECK(exportedChains == expectedChains);
        CHECK_FALSE(std::filesystem::exists(harness.dataRoot / "sessions"));

        harness.pressAndWait(harness.panel().detectView().generateChainSetButton());
        REQUIRE(harness.workflow().runtimeState() == ui::RuntimeState::Idle);
        CHECK(harness.workflow().chainCycleIds().size() ==
              static_cast<size_t>(expectedChains * kCyclesPerChain));
    }

    SECTION("Cycles marked bad are left out of picks, chain sets and export fill")
    {
        PanelHarness harness("excluded_cycles");
        auto &workflow = harness.workflow();
        auto &view = harness.panel().detectView();
        harness.importSine();
        harness.panel().exportView().targetFrameBox().setSelectedId(kCyclesPerExcludingChain,
                                                                    juce::sendNotificationSync);
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();

        const auto &available = workflow.availableCycleIds();
        REQUIRE(available.size() > kPickableCycles);
        const std::vector<std::string> excluded(available.begin(), available.end() - kPickableCycles);
        workflow.setCycleQuality(excluded, false);
        harness.panel().refreshView();
        CHECK(workflow.effectiveChainMultiplier() == kPickableCycles / kCyclesPerExcludingChain);

        const auto isExcluded = [&excluded](const std::string &id) {
            return std::find(excluded.begin(), excluded.end(), id) != excluded.end();
        };
        const auto checkChain = [&](const int cycles) {
            REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
            REQUIRE(workflow.chainCycleIds().size() == static_cast<size_t>(cycles));
            CHECK(std::none_of(workflow.chainCycleIds().begin(), workflow.chainCycleIds().end(), isExcluded));
        };
        harness.pressAndWait(view.generateChainSetButton());
        checkChain((kPickableCycles / kCyclesPerExcludingChain) * kCyclesPerExcludingChain);
        harness.pressAndWait(view.autoPickButton());
        checkChain(kCyclesPerExcludingChain);

        harness.chooseFolders();
        harness.pressAndWait(harness.panel().exportView().exportButton());
        REQUIRE_FALSE(workflow.lastError());
        int exportedCycles = 0;
        for (const auto &entry : std::filesystem::recursive_directory_iterator(harness.dataRoot / "exports"))
        {
            if (entry.path().filename() != "export.json")
            {
                continue;
            }
            const auto manifest = juce::JSON::parse(ui::helpers::juceFileFromPath(entry.path()));
            for (const auto &chain : *manifest["chains"].getArray())
            {
                for (const auto &cycle : *chain["cycles"].getArray())
                {
                    ++exportedCycles;
                    CHECK_FALSE(isExcluded(ui::WorkflowChainManager::makeCycleLabel(cycle["cycle_id"])));
                }
            }
        }
        CHECK(exportedCycles == (kPickableCycles / kCyclesPerExcludingChain) * kCyclesPerExcludingChain);

        workflow.setCycleQuality(excluded, true);
        CHECK(workflow.effectiveChainMultiplier() > kPickableCycles / kCyclesPerExcludingChain);
    }

    SECTION("Generate Chain Set with Unbounded builds the chains the picks fill, up to the chain limit")
    {
        PanelHarness harness("unbounded_chain_set");
        auto &workflow = harness.workflow();
        auto &view = harness.panel().detectView();
        harness.importSine();
        harness.panel().exportView().targetFrameBox().setSelectedId(kCyclesPerChain, juce::sendNotificationSync);
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();

        auto &toggle = view.selectionUnboundedToggle();
        toggle.setToggleState(true, juce::dontSendNotification);
        toggle.onClick();
        REQUIRE(workflow.selectionSettings().unbounded);

        view.selectionChainLimitBox().setSelectedId(kChainCount, juce::sendNotificationSync);
        REQUIRE(workflow.selectionSettings().chainLimit == kChainCount);
        harness.pressAndWait(view.generateChainSetButton());
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        CHECK(workflow.chainCycleIds().size() == static_cast<size_t>(kChainCount * kCyclesPerChain));

        view.selectionChainLimitBox().setSelectedId(core::constants::kSelectionChainMultiplierMax,
                                                    juce::sendNotificationSync);
        harness.pressAndWait(view.generateChainSetButton());
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Idle);
        const auto cycles = static_cast<int>(workflow.availableCycleIds().size());
        const auto expectedChains = std::min(cycles / kCyclesPerChain, core::constants::kSelectionChainMultiplierMax);
        REQUIRE(expectedChains > kChainCount);
        CHECK(workflow.chainCycleIds().size() == static_cast<size_t>(expectedChains * kCyclesPerChain));
    }

    SECTION("The Export tab shows what a pick chose and Re-Pick moves to the next seed")
    {
        PanelHarness harness("pick_summary");
        auto &workflow = harness.workflow();
        harness.importSine();
        auto selection = workflow.selectionSettings();
        selection.similarityLimit = 1.0f;
        selection.targetCount = kCyclesPerChain;
        REQUIRE(workflow.setSelectionSettings(selection));
        harness.panel().refreshView();
        harness.analyzeAndWait();

        auto &status = harness.panel().exportView().statusLabel();
        CHECK(status.getHeight() > 0);
        harness.pressAndWait(harness.panel().detectView().repickButton());
        CHECK(workflow.selectionSettings().seed == selection.seed + 1);
        INFO(status.getText().toStdString());
        INFO(workflow.lastErrorDetail());
        CHECK(status.getText().contains("Picked 16 cycles (seed 1)"));
        CHECK(status.getText().contains("Similarity limit 1.00"));
    }

    SECTION("Export auditions the focused cycle and displays its preparation policy")
    {
        PanelHarness harness("export_preview");
        harness.importSine(kRecentSampleRate);
        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::DetectAnalyze));
        harness.panel().refreshView();
        harness.analyzeAndWait();
        REQUIRE(harness.workflow().hasDetectionResults());
        REQUIRE(harness.workflow().addCycleToChain(harness.workflow().getCycleId(0)));
        harness.panel().refreshView();
        REQUIRE_FALSE(harness.workflow().chainCycleIds().empty());
        harness.panel().libraryView().chainList().selectRow(0);
        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::ChainExport));
        harness.panel().refreshView();
        auto &view = harness.panel().exportView();
        REQUIRE(view.previewButton().isEnabled());
        REQUIRE(view.previewButton().onClick);
        view.previewButton().onClick();
        CHECK(harness.workflow().preview().active);
        CHECK(view.previewButton().getButtonText() == "Stop Preview");
        CHECK(view.previewPolicyLabel().getText().contains("48000 Hz"));
        CHECK(view.previewPolicyLabel().getText().contains("quantization"));
        CHECK(view.previewPolicyLabel().getText().contains("omits export quantization and dither"));
        view.previewButton().onClick();
        CHECK_FALSE(harness.workflow().preview().active);
    }
}

TEST_CASE("Detect tab", "[ui][panel][detect][manual][scenario][keyboard]")
{
    SECTION("Failed analysis clears results and preview")
    {
        PanelHarness harness("failed_analysis");
        harness.importSine();

        harness.analyzeAndWait();
        REQUIRE(harness.workflow().runtimeState() == ui::RuntimeState::Idle);
        const auto committed = harness.panel().currentAnalysisCache();
        REQUIRE(committed != nullptr);
        REQUIRE_FALSE(committed->detection.cycles.empty());
        auto &detectStatus = harness.panel().detectView().detectStatus();
        CHECK(detectStatus.getText() == juce::String(harness.workflow().status().detectGuidance));
        const auto normalStatusHeight = detectStatus.getHeight();

        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::ChainExport));
        harness.panel().exportView().detailsToggle().setToggleState(true, juce::dontSendNotification);
        harness.panel().refreshView();
        CHECK(harness.panel().exportView().diagnosticsView().getText().contains("Voiced frames:"));
        REQUIRE(harness.workflow().selectTab(ui::WorkflowTab::DetectAnalyze));
        harness.panel().refreshView();

        auto settings = harness.workflow().detectionSettings();
        settings.minCycleRms = kRejectEveryCycleRms;
        REQUIRE(harness.workflow().setDetectionSettings(settings));
        harness.analyzeAndWait();

        REQUIRE(harness.workflow().runtimeState() == ui::RuntimeState::Idle);
        REQUIRE(harness.workflow().lastError().has_value());
        CHECK(harness.panel().detectView().analyzeButton().isEnabled());
        CHECK_FALSE(harness.panel().currentAnalysisCache());
        CHECK(harness.workflow().availableCycleIds().empty());
        CHECK(harness.workflow().chainCycleIds().empty());
        CHECK(harness.panel().detectView().detectFrameView().sampleCount() == 0);
        const auto status = detectStatus.getText();
        CHECK(status.startsWith("Not enough cycles"));
        CHECK(detectStatus.getTooltip() == status);
        CHECK_FALSE(status.contains("Voiced frames:"));
        CHECK(detectStatus.getHeight() > normalStatusHeight);
    }

    SECTION("Detected cycles fill rows across the window and keep their selection on resize")
    {
        PanelHarness harness("detect_cycle_grid");
        harness.editor.setSize(1340, 960);
        auto &grid = harness.panel().detectView().cycleGrid();
        CHECK_FALSE(grid.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
        harness.seedChain();

        auto *rows = dynamic_cast<juce::ListBox *>(grid.getChildComponent(0));
        REQUIRE(rows != nullptr);
        auto *firstRow = rows->getComponentForRowNumber(0);
        REQUIRE(firstRow != nullptr);
        const auto wideColumns = firstRow->getNumChildComponents();
        CHECK(wideColumns > 5);
        CHECK(childButton(*firstRow, "Cycle 2").getX() > childButton(*firstRow, "Cycle 1").getX());

        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::homeKey)));
        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
        CHECK(harness.workflow().focusedCycleId() == 2);
        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::upKey)));
        CHECK(harness.workflow().focusedCycleId() == 2);
        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::downKey)));
        const auto selectedCycle = wideColumns + 2;
        CHECK(harness.workflow().focusedCycleId() == selectedCycle);

        harness.editor.setSize(760, 660);
        firstRow = rows->getComponentForRowNumber(0);
        REQUIRE(firstRow != nullptr);
        const auto compactColumns = firstRow->getNumChildComponents();
        REQUIRE(compactColumns > 1);
        CHECK(compactColumns < wideColumns);
        CHECK(harness.workflow().focusedCycleId() == selectedCycle);
        CHECK(grid.selectedCycleIndex() == selectedCycle - 1);
        auto *selectedRow = rows->getComponentForRowNumber((selectedCycle - 1) / compactColumns);
        REQUIRE(selectedRow != nullptr);
        CHECK(childButton(*selectedRow, "Cycle " + juce::String(selectedCycle)).getToggleState());

        auto &view = harness.panel().detectView();
        view.detectTierAdvancedButton().onClick();
        CHECK(grid.getHeight() >= 2 * rows->getRowHeight());
        CHECK(view.detectFrameView().getHeight() >= 2 * rows->getRowHeight());
        CHECK(view.advancedSettingsViewport()->getHeight() >= rows->getRowHeight());
        CHECK(grid.selectedCycleIndex() == selectedCycle - 1);

        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::endKey)));
        CHECK(harness.workflow().focusedCycleId() == kSeededCycleCount);
        const auto lastIndex = kSeededCycleCount - 1;
        auto *lastRow = rows->getComponentForRowNumber(lastIndex / compactColumns);
        REQUIRE(lastRow != nullptr);
        CHECK(lastRow->getNumChildComponents() == lastIndex % compactColumns + 1);
        CHECK(childButton(*lastRow, "Cycle " + juce::String(kSeededCycleCount)).getToggleState());

        grid.setCycles({});
        CHECK(grid.selectedCycleIndex() == -1);
        CHECK_FALSE(grid.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
    }

    SECTION("Each detected cycle keeps its own boundaries across a silent gap")
    {
        PanelHarness harness("gap_boundaries");
        const auto source = harness.dataRoot / "gap.wav";
        const auto tone = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        auto samples = tone;
        samples.resize(samples.size() + kSilentGapSamples, 0.0f);
        samples.insert(samples.end(), tone.begin(), tone.end());
        REQUIRE(wfcttl::tests::writeWavSamples(source, wfcttl::tests::kDefaultBufferSampleRate, samples));
        harness.workflow().importSources({source});
        harness.panel().refreshView();
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();

        const auto cache = harness.panel().currentAnalysisCache();
        REQUIRE(cache != nullptr);
        const auto &cycles = cache->detection.cycles;
        REQUIRE(cache->detection.boundaries.size() > cycles.size() + 1U);
        const auto last = static_cast<int>(cycles.size()) - 1;
        CHECK(harness.workflow().getCycleBoundaries(last) ==
              std::vector<int>{cycles.back().startSample, cycles.back().endSample});
    }

    SECTION("Correction scenario adjusts only the selected detected cycle")
    {
        using ui::helpers::DataHelpers;
        constexpr int firstCandidate = 0;
        constexpr int secondCandidate = 1;
        constexpr int boundaryShift = 8;
        PanelHarness harness("manual_scenario");
        const auto source = harness.dataRoot / "manual.wav";
        const auto samples = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        REQUIRE(wfcttl::tests::writeWavSamples(source, kRecentSampleRate, samples));
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();
        auto &view = panel.detectView();
        workflow.importSources({source});
        REQUIRE(workflow.selectTab(ui::WorkflowTab::DetectAnalyze));
        panel.refreshView();

        harness.allowRepeatedShapes();

        REQUIRE_FALSE(view.getLocalBounds().isEmpty());
        for (const auto *child : view.getChildren())
        {
            const auto *button = dynamic_cast<const juce::Button *>(child);
            CHECK((button == nullptr || button->getButtonText() != "Add Cycle"));
        }
        CHECK(workflow.availableCycleIds().empty());
        CHECK_FALSE(childButton(view, "Remove Selected").getBounds().isEmpty());
        CHECK_FALSE(childButton(view, "Remove Selected").isEnabled());

        harness.editor.setSize(1340, 960);
        harness.analyzeAndWait();
        auto &frame = view.detectFrameView();
        REQUIRE(frame.sampleCount() > 0);
        frame.setZoomLevel(1.0f);
        frame.setScrollOffset(kRegionStart);
        const auto zoomBefore = frame.zoomLevel();
        const auto scrollBefore = frame.scrollOffset();
        REQUIRE(scrollBefore > 0);
        panel.refreshView();
        CHECK(frame.zoomLevel() == Approx(zoomBefore));
        CHECK(frame.scrollOffset() == scrollBefore);

        REQUIRE(workflow.hasDetectionResults());
        const auto firstSpan = workflow.getCycleBoundaries(firstCandidate);
        const auto secondSpan = workflow.getCycleBoundaries(secondCandidate);
        REQUIRE(firstSpan.size() == 2);
        REQUIRE(secondSpan.size() == 2);
        REQUIRE(firstSpan[1] - firstSpan[0] > boundaryShift);
        REQUIRE(view.onCycleSelected);
        view.onCycleSelected(firstCandidate);
        REQUIRE(childButton(view, "Remove Selected").isEnabled());
        const auto before = DataHelpers::focusedCycleSamples(panel);
        REQUIRE(before.size() == static_cast<size_t>(firstSpan[1] - firstSpan[0]));
        const std::vector<int> adjusted{firstSpan[0] + boundaryShift, firstSpan[1]};
        REQUIRE(view.onBoundaryEditToggled);
        REQUIRE(view.onBoundarySnapToggled);
        view.onBoundaryEditToggled(true);
        view.onBoundarySnapToggled(false);

        const auto cache = panel.currentAnalysisCache();
        REQUIRE(cache);
        REQUIRE(frame.sampleCount() == static_cast<int>(cache->overview->samples()->size()));
        REQUIRE(frame.boundaries() == firstSpan);
        REQUIRE(view.onPreviewClicked);
        view.onPreviewClicked();
        REQUIRE(workflow.preview().active);
        frame.setZoomLevel(1.0f);
        frame.setScrollOffset(firstSpan[0]);
        const auto startX = static_cast<float>(firstSpan[0] - frame.scrollOffset());
        const auto endX = static_cast<float>(firstSpan[1] - frame.scrollOffset());
        const auto point = [](const float x) { return juce::Point<float>{x, 0.0f}; };
        const auto mouseEvent = [&](const float x, const float downX, const int buttons, const bool dragged) {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point(x),
                                    juce::ModifierKeys(buttons), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                    &frame, &frame, now, point(downX), now, 1, dragged);
        };
        constexpr auto leftButton = juce::ModifierKeys::leftButtonModifier;
        constexpr auto rightButton = juce::ModifierKeys::rightButtonModifier;
        const auto interiorX = (startX + endX) / 2.0f;
        frame.mouseDown(mouseEvent(interiorX, interiorX, leftButton, false));
        frame.mouseDrag(mouseEvent(interiorX + boundaryShift, interiorX, leftButton, true));
        frame.mouseUp(mouseEvent(interiorX + boundaryShift, interiorX, 0, true));
        frame.mouseDown(mouseEvent(endX, endX, rightButton, false));
        frame.mouseUp(mouseEvent(endX, endX, 0, false));
        CHECK(frame.boundaries() == firstSpan);
        CHECK(workflow.getCycleBoundaries(firstCandidate) == firstSpan);

        const auto candidates = workflow.availableCycleIds();
        REQUIRE(frame.hitTestBoundary(static_cast<int>(startX)) == firstCandidate);
        REQUIRE(panel.detectBoundaryEditModeEnabledState());
        frame.mouseDown(mouseEvent(startX, startX, leftButton, false));
        frame.mouseDrag(mouseEvent(startX + boundaryShift / 2, startX, leftButton, true));
        frame.mouseDrag(mouseEvent(startX + boundaryShift, startX, leftButton, true));
        REQUIRE(workflow.getCycleBoundaries(firstCandidate) == adjusted);
        CHECK(workflow.preview().active);
        frame.mouseUp(mouseEvent(startX + boundaryShift, startX, 0, true));
        CHECK(workflow.availableCycleIds() == candidates);
        CHECK(workflow.getCycleBoundaries(firstCandidate) == adjusted);
        CHECK(workflow.getCycleBoundaries(secondCandidate) == secondSpan);
        const auto after = DataHelpers::focusedCycleSamples(panel);
        CHECK(after.size() == before.size() - static_cast<size_t>(boundaryShift));
        CHECK(after == david303ttl::wfcTTL::dsp::extractLoop(*cache->overview->samples(), adjusted[0], adjusted[1]));
        const auto previewInput = DataHelpers::focusedCyclePreviewRequest(panel);
        REQUIRE(previewInput);
        CHECK(previewInput->sourceSamples == cache->overview->samples());
        CHECK(previewInput->sourceStartSample == static_cast<size_t>(adjusted[0]));
        CHECK(previewInput->sourceSampleCount == after.size());
        const auto readoutMatches = [&](const juce::Component *child) {
            const auto *label = dynamic_cast<const juce::Label *>(child);
            return label != nullptr && !label->getBounds().isEmpty() &&
                   label->getText().contains("Start " + juce::String(adjusted[0]) + " samples") &&
                   label->getText().contains("End " + juce::String(adjusted[1]) + " samples") &&
                   label->getText().contains(" ms");
        };
        CHECK(std::ranges::any_of(view.getChildren(), readoutMatches));
        REQUIRE(view.onUndoClicked);
        view.onUndoClicked();
        CHECK(frame.boundaries() == firstSpan);
        CHECK(DataHelpers::focusedCycleSamples(panel) == before);
        CHECK(workflow.preview().active);
        REQUIRE(view.onRedoClicked);
        view.onRedoClicked();
        CHECK(frame.boundaries() == adjusted);
        CHECK(DataHelpers::focusedCycleSamples(panel) == after);
        CHECK(workflow.getCycleBoundaries(secondCandidate) == secondSpan);
        CHECK(workflow.preview().active);

        REQUIRE(view.reextractButton().isEnabled());
        harness.pressAndWait(view.reextractButton());
        REQUIRE_FALSE(workflow.lastError().has_value());
        CHECK(workflow.availableCycleIds() == candidates);
        CHECK(workflow.getCycleBoundaries(firstCandidate) == adjusted);
        CHECK(workflow.getCycleBoundaries(secondCandidate) == secondSpan);
        CHECK_FALSE(view.reextractButton().isEnabled());

        REQUIRE(view.resetBoundariesButton().isEnabled());
        view.resetBoundariesButton().onClick();
        CHECK(workflow.getCycleBoundaries(firstCandidate) == firstSpan);
        CHECK(DataHelpers::focusedCycleSamples(panel) == before);

        REQUIRE(workflow.editCycleBoundaries(candidates.front(), adjusted[0], adjusted[1]));
        panel.refreshView();
        auto &snap = childButton(view, "Snap to ZC");
        REQUIRE(snap.isEnabled());
        snap.onClick();
        const auto startCrossing = ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(*cache->overview->samples(), adjusted[0]);
        const auto endCrossing = ui::FrameViewComponent::snapBoundarySampleToZeroCrossing(*cache->overview->samples(), adjusted[1]);
        CHECK(workflow.getCycleBoundaries(firstCandidate) == std::vector<int>{startCrossing, endCrossing});

        const auto availableBeforeRemoval = workflow.availableCycleIds();
        const auto removedCycleId = availableBeforeRemoval[secondCandidate];
        const auto removedSpan = workflow.getCycleBoundaries(secondCandidate);
        REQUIRE(removedSpan.size() == 2U);
        REQUIRE(workflow.removeCycles({secondCandidate}));
        panel.refreshView();
        CHECK(std::find(workflow.availableCycleIds().begin(), workflow.availableCycleIds().end(), removedCycleId) ==
              workflow.availableCycleIds().end());
        REQUIRE(view.reextractButton().isEnabled());
        harness.pressAndWait(view.reextractButton());
        CHECK(std::find(workflow.availableCycleIds().begin(), workflow.availableCycleIds().end(), removedCycleId) ==
              workflow.availableCycleIds().end());

        const auto cacheAfterReextract = panel.currentAnalysisCache();
        REQUIRE(cacheAfterReextract);
        REQUIRE(view.onUndoClicked);
        view.onUndoClicked();
        CHECK(workflow.availableCycleIds() == availableBeforeRemoval);
        const auto restoredSpan = workflow.effectiveCycleSpan(removedCycleId);
        REQUIRE(restoredSpan);
        const std::pair<int, int> expectedRemovedSpan{removedSpan[0], removedSpan[1]};
        CHECK(*restoredSpan == expectedRemovedSpan);

        const auto sourceSnapshot = DataHelpers::buildCycleSourceSnapshot(panel);
        REQUIRE(sourceSnapshot);
        const auto restoredCandidate = std::find_if(sourceSnapshot->items.begin(), sourceSnapshot->items.end(),
                                                    [&removedCycleId](const auto &item) {
                                                        return ui::WorkflowChainManager::makeCycleLabel(item.cycleId) ==
                                                               removedCycleId;
                                                    });
        REQUIRE(restoredCandidate != sourceSnapshot->items.end());
        CHECK(restoredCandidate->featuresNeedRefresh);
        CHECK(restoredCandidate->sourceStartSample == cacheAfterReextract->sourceStartSample + removedSpan[0]);
        CHECK(restoredCandidate->sourceEndSample == cacheAfterReextract->sourceStartSample + removedSpan[1]);
        CHECK(restoredCandidate->samples ==
              dsp::extractLoop(*cacheAfterReextract->overview->samples(), removedSpan[0], removedSpan[1]));
    }

    SECTION("Detect filters the full grid on release independently of chain size")
    {
        PanelHarness harness("slider_release");
        auto &workflow = harness.workflow();
        harness.importSine();
        harness.allowRepeatedShapes();
        harness.analyzeAndWait();
        auto &view = harness.panel().detectView();
        auto &limit = view.selectionSimilarityLimitBasicSlider();
        const auto raw = harness.panel().currentAnalysisCache();
        REQUIRE(raw);
        const auto initialCount = workflow.availableCycleIds().size();
        REQUIRE(initialCount > 1);
        CHECK(workflow.chainCycleIds().empty());
        limit.onDragStart();
        limit.setValue(0.01, juce::sendNotificationSync);
        CHECK(workflow.runtimeState() == ui::RuntimeState::Idle);
        CHECK(workflow.availableCycleIds().size() == initialCount);
        limit.onDragEnd();
        harness.waitForWorker();
        CHECK(harness.panel().currentAnalysisCache() == raw);
        CHECK(workflow.currentTab() == ui::WorkflowTab::DetectAnalyze);
        CHECK(workflow.chainCycleIds().empty());
        CHECK(workflow.availableCycleIds().size() == 1);
        CHECK(view.detectSharedSettingsHint().getText().contains("1 unique"));
        harness.pressAndWait(view.autoPickButton());
        CHECK(view.detectStatus().getText().contains("Picked 1 of"));
        REQUIRE(workflow.chainCycleIds().size() == 1);
        CHECK(workflow.chainCycleIds().front() == workflow.availableCycleIds().front());

        auto &length = view.detectMaxCycleLengthSlider();
        length.onDragStart();
        length.setValue(kSinePeriodSamples * 2, juce::sendNotificationSync);
        CHECK(workflow.runtimeState() == ui::RuntimeState::Idle);
        length.onDragEnd();
        harness.waitForWorker();
        CHECK(harness.panel().currentAnalysisCache() != raw);
        CHECK(workflow.availableCycleIds().size() == 1);
        CHECK(workflow.chainCycleIds().empty());

        limit.onDragStart();
        limit.setValue(1.0, juce::sendNotificationSync);
        limit.onDragEnd();
        harness.waitForWorker();
        CHECK_FALSE(workflow.lastError());
        CHECK(workflow.currentTab() == ui::WorkflowTab::DetectAnalyze);
        CHECK(workflow.chainCycleIds().empty());
        const auto ids = workflow.availableCycleIds();
        REQUIRE(ids.size() > 1);
        harness.panel().exportView().targetFrameBox().setSelectedId(kCyclesPerChain, juce::sendNotificationSync);
        CHECK(workflow.availableCycleIds() == ids);

        auto &tolerance = view.detectCycleToleranceSlider();
        tolerance.onDragStart();
        tolerance.setValue(0.25, juce::sendNotificationSync);
        tolerance.onDragEnd();
        REQUIRE(workflow.runtimeState() == ui::RuntimeState::Running);
        harness.waitForWorker();
        CHECK(workflow.currentTab() == ui::WorkflowTab::DetectAnalyze);
        CHECK_FALSE(workflow.lastError());
    }

    SECTION("Ctrl+I and Ctrl+Shift+I include and exclude the selected detected cycle, and a reversed prefilter range is reported and not applied")
    {
        PanelHarness harness("detect_shortcuts");
        harness.seedChain();
        REQUIRE(harness.panel().handleKeyPress(juce::KeyPress('2', juce::ModifierKeys::ctrlModifier, 0)));
        REQUIRE(harness.workflow().currentTab() == ui::WorkflowTab::DetectAnalyze);
        auto &grid = harness.panel().detectView().cycleGrid();
        REQUIRE(grid.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
        const auto row = grid.selectedCycleIndex();
        REQUIRE(row >= 0);
        const auto cycleId = harness.workflow().getCycleId(row);

        REQUIRE(harness.panel().handleKeyPress(
            juce::KeyPress('I', juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier, 0)));
        REQUIRE_FALSE(harness.workflow().getCycleCuration(cycleId).isGood);
        REQUIRE(harness.panel().handleKeyPress(juce::KeyPress('I', juce::ModifierKeys::ctrlModifier, 0)));
        REQUIRE(harness.workflow().getCycleCuration(cycleId).isGood);

        auto &view = harness.panel().detectView();
        view.detectTierAdvancedButton().onClick();
        view.onCentroidRangeChanged("500,100");
        CHECK(view.operationStatusLabel().getText() == "Centroid range must be two nonnegative frequencies, low then high.");
        CHECK_FALSE(harness.workflow().selectionSettings().prefilterRules.centroidRangeHz.has_value());
        view.onMinConfidenceChanged("5");
        CHECK(view.operationStatusLabel().getText() == "Min confidence must be between 0 and 1.");
        CHECK_FALSE(harness.workflow().selectionSettings().prefilterRules.minConfidence.has_value());
    }
}

namespace {

void writeUncleanSession(const std::filesystem::path &root, const int targetFrameCount)
{
    david303ttl::wfcTTL::app::SessionManager session;
    REQUIRE(session.beginRecoveryTracking(root));
    david303ttl::wfcTTL::app::RecoverySnapshot snapshot;
    snapshot.targetFrameCount = targetFrameCount;
    snapshot.frameLength = 367;
    snapshot.currentTab = "Import";
    REQUIRE(session.persistRecoverySnapshot(snapshot));
}

void answerRecoveryPrompt(const int keyCode)
{
    const auto promptShown = [] {
        return dynamic_cast<juce::AlertWindow *>(juce::Component::getCurrentlyModalComponent()) != nullptr;
    };
    REQUIRE(dispatchUntil(promptShown));
    auto *alert = dynamic_cast<juce::AlertWindow *>(juce::Component::getCurrentlyModalComponent());
    REQUIRE(static_cast<juce::Component *>(alert)->keyPressed(juce::KeyPress(keyCode)));
    REQUIRE(dispatchUntil([] { return juce::Component::getCurrentlyModalComponent() == nullptr; }));
}

}

TEST_CASE("Panel shell: workers, log, settings tab, shortcuts and recovery", "[ui][operation-completion][panel][log][settings][cancel][keyboard][recovery]")
{
    SECTION("Worker results reach the message thread only while the owner exists")
    {
        const juce::ScopedJuceInitialiser_GUI juceGui;
        auto owner = std::make_unique<juce::Component>();
        auto applied = 0;
        std::thread::id thread;
        const auto deliver = ui::operations::makeWorkflowMessageCallback(
            *owner, [&](juce::Component &, const int result) {
                applied += result;
                thread = std::this_thread::get_id();
            });

        std::thread([&] { deliver(1); }).join();
        REQUIRE(applied == 0);
        dispatchPendingMessages();
        REQUIRE(applied == 1);
        REQUIRE(thread == std::this_thread::get_id());

        std::thread([&] { deliver(2); }).join();
        owner.reset();
        dispatchPendingMessages();
        REQUIRE(applied == 1);
    }

    SECTION("The panel logs its start, shows the settings tab, resolves shortcuts from key codes and cancels a running operation from any tab")
    {
        PanelHarness harness("panel_shell");
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();

        const auto lines = wfcttl::tests::readLogLines(harness.dataRoot);
        REQUIRE_FALSE(lines.empty());
        REQUIRE(lines.front().find(" INFO app start version=") != std::string::npos);
        REQUIRE(std::filesystem::is_regular_file(harness.dataRoot / "session_recovery.json"));
        REQUIRE(panel.libraryFolder().empty());
        REQUIRE(panel.exportFolder().empty());

        harness.chooseFolders();
        panel.refreshView();
        const auto stepBefore = workflow.currentTab();
        panel.showSettingsTab();
        panel.refreshView();
        auto &settings = panel.settingsView();
        CHECK(settings.libraryFolderLabel().getText() == ui::helpers::displayText(panel.libraryFolder()));
        CHECK(settings.processingRateLabel().getText().contains(juce::String(panel.processingSampleRate())));
        CHECK(settings.versionLabel().getText().contains(juce::String(core::kAppVersion)));
        CHECK(workflow.currentTab() == stepBefore);
        REQUIRE(panel.handleKeyPress(juce::KeyPress('1', juce::ModifierKeys::ctrlModifier, 0)));
        CHECK(workflow.currentTab() == ui::WorkflowTab::Import);

        auto &frameView = panel.importView().importFrameView();
        frameView.setBounds(0, 0, 400, 100);
        frameView.setSamples(std::vector<float>(48000, 0.25f));
        const auto zoomBefore = frameView.zoomLevel();
        REQUIRE(panel.handleKeyPress(juce::KeyPress('=', juce::ModifierKeys::ctrlModifier, 0)));
        REQUIRE(frameView.zoomLevel() > zoomBefore);
        REQUIRE(panel.handleKeyPress(juce::KeyPress('-', juce::ModifierKeys::ctrlModifier, 0)));
        REQUIRE(frameView.zoomLevel() == Approx(zoomBefore));
        REQUIRE_FALSE(panel.handleKeyPress(juce::KeyPress('=', juce::ModifierKeys::noModifiers, 0)));

        harness.seedChain();
        auto &cancel = childButton(panel, "Cancel Operation");
        CHECK_FALSE(cancel.isVisible());
        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        panel.refreshView();
        CHECK(cancel.isVisible());
        CHECK(cancel.getHeight() > 0);
        CHECK_FALSE(childButton(panel.importView(), "15s").isEnabled());
        cancel.onClick();
        CHECK(workflow.runtimeState() == ui::RuntimeState::Canceling);
    }

    SECTION("After an unclean shutdown Enter restores and Escape discards the saved session")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("recovery_prompt");
        writeUncleanSession(root, 37);
        PanelHarness harness(root);
        const auto targetBefore = harness.workflow().selectionSettings().targetCount;
        REQUIRE(targetBefore != 37);

        SECTION("Enter restores")
        {
            answerRecoveryPrompt(juce::KeyPress::returnKey);
            REQUIRE(harness.workflow().selectionSettings().targetCount == 37);
        }
        SECTION("Escape discards")
        {
            answerRecoveryPrompt(juce::KeyPress::escapeKey);
            REQUIRE(harness.workflow().selectionSettings().targetCount == targetBefore);
        }
    }
}

TEST_CASE("Import tab", "[ui][panel][import][viewport][sample-rate]")
{
    SECTION("A recent source is activated by choosing it, not by selecting its row")
    {
        PanelHarness harness("recent_activation");
        auto &workflow = harness.workflow();
        auto &list = harness.panel().importView().recentFilesList();
        const auto older = harness.dataRoot / "older.wav";
        const auto newer = harness.dataRoot / "newer.wav";
        const auto samples = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        REQUIRE(wfcttl::tests::writeWavSamples(older, kRecentSampleRate, samples));
        REQUIRE(wfcttl::tests::writeWavSamples(newer, kRecentSampleRate, samples));
        workflow.importSources({older});
        workflow.importSources({newer});
        harness.panel().refreshView();

        list.selectRow(1);
        CHECK(workflow.activeSource() == newer);

        list.keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
        CHECK(workflow.activeSource() == older);

        harness.commitSeededAnalysis();
        list.keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
        CHECK(workflow.hasDetectionResults());
    }

    SECTION("Dropping sources imports the first and queues the rest")
    {
        PanelHarness harness("drop_sources");
        auto &view = harness.panel().importView();
        auto &workflow = harness.workflow();
        const auto first = harness.dataRoot / L"źródło.wav";
        const auto second = harness.dataRoot / L"second.wav";
        const auto samples = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        REQUIRE(wfcttl::tests::writeWavSamples(first, kRecentSampleRate, samples));
        REQUIRE(wfcttl::tests::writeWavSamples(second, kRecentSampleRate, samples));
        const juce::StringArray paths{ui::helpers::displayText(first), ui::helpers::displayText(second)};
        REQUIRE(view.isInterestedInFileDrag(paths));
        view.filesDropped(paths, 0, 0);
        CHECK(workflow.activeSource() == first);
        REQUIRE(workflow.queuedSources() == std::vector<std::filesystem::path>{second});

        view.filesDropped(juce::StringArray{ui::helpers::displayText(harness.dataRoot / "invalid.txt")}, 0, 0);
        CHECK(workflow.activeSource() == first);
        CHECK(workflow.queuedSources() == std::vector<std::filesystem::path>{second});
        childButton(view, "Activate Queue Head").onClick();
        CHECK(workflow.activeSource() == second);
        CHECK(workflow.queuedSources().empty());

        REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
        harness.panel().refreshView();
        CHECK_FALSE(view.isInterestedInFileDrag(paths));
        view.filesDropped(paths, 0, 0);
        CHECK(workflow.activeSource() == second);
    }

    SECTION("The Import view shows disabled toggles, grows with the editor, centres region bounds and fits the file and region")
    {
        constexpr int kSourceSampleCount = 96000;
        constexpr int kRegionStartSample = 12000;
        constexpr int kRegionEndSample = 36000;
        PanelHarness harness("import_view");
        auto &panel = harness.panel();
        auto &view = panel.importView();
        auto &waveform = view.importFrameView();

        view.setImportActionsEnabled(true, false, false, false, false, false);
        view.setUseRegionToggleState(true);
        view.setPresetRangeLockToggleState(false);
        int checked = 0;
        for (auto *child : view.getChildren())
        {
            const auto *toggle = dynamic_cast<juce::ToggleButton *>(child);
            if (toggle == nullptr)
            {
                continue;
            }
            const auto expected = toggle->getButtonText() == juce::String("Enable Analysis Region");
            CHECK(toggle->getToggleState() == expected);
            CHECK_FALSE(toggle->isEnabled());
            ++checked;
        }
        CHECK(checked == 2);

        const auto &recent = view.recentFilesList();
        const auto &queued = view.queuedFilesList();
        harness.editor.setSize(760, 660);
        const auto compactWaveform = waveform.getBounds();
        const auto compactRecent = recent.getBounds();
        REQUIRE_FALSE(compactWaveform.isEmpty());
        REQUIRE_FALSE(compactRecent.isEmpty());
        REQUIRE_FALSE(queued.getBounds().isEmpty());
        CHECK(compactRecent.getRight() < compactWaveform.getX());
        CHECK(queued.getY() > compactRecent.getBottom());

        harness.editor.setSize(1340, 960);
        CHECK(waveform.getWidth() > compactWaveform.getWidth());
        CHECK(waveform.getHeight() > compactWaveform.getHeight());
        CHECK(recent.getHeight() > compactRecent.getHeight());
        CHECK(waveform.getRight() == view.getWidth());
        CHECK(recent.getX() == 0);

        waveform.setSamples(wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles));
        REQUIRE(waveform.sampleCount() == kSinePeriodSamples * kSineCycles);
        REQUIRE(waveform.getWidth() > 0);
        REQUIRE(harness.workflow().setAnalysisRegion({kRegionStart, kRegionEnd, true}, waveform.sampleCount()));
        waveform.setZoomLevel(kRegionJumpZoom);
        const auto offsetFor = [&waveform](const int sample) {
            return static_cast<int>(static_cast<float>(sample) * kRegionJumpZoom) - waveform.getWidth() / 2;
        };
        view.onGoToRegionEndClicked();
        CHECK(waveform.scrollOffset() == offsetFor(kRegionEnd));
        view.onGoToRegionStartClicked();
        CHECK(waveform.scrollOffset() == offsetFor(kRegionStart));

        harness.editor.setSize(760, 660);
        waveform.setSamples(std::vector<float>(kSourceSampleCount, 0.25f));
        waveform.setSampleRate(static_cast<float>(kRecentSampleRate));
        REQUIRE(waveform.getWidth() > 0);
        REQUIRE(harness.workflow().setAnalysisRegion({kRegionStartSample, kRegionEndSample, true}, kSourceSampleCount));
        panel.refreshView();

        waveform.setZoomLevel(1.0f);
        waveform.setScrollOffset(1000);
        REQUIRE(childButton(view, "Fit File").onClick);
        childButton(view, "Fit File").onClick();
        CHECK(waveform.scrollOffset() == 0);
        CHECK(waveform.totalWidth() <= waveform.getWidth() + 1);

        waveform.setZoomLevel(1.0f);
        waveform.setScrollOffset(0);
        REQUIRE(childButton(view, "Fit Region").onClick);
        childButton(view, "Fit Region").onClick();
        const auto zoom = waveform.zoomLevel();
        const auto visibleRegionStart =
            static_cast<int>(std::round(static_cast<float>(kRegionStartSample) * zoom)) - waveform.scrollOffset();
        const auto visibleRegionEnd =
            static_cast<int>(std::round(static_cast<float>(kRegionEndSample) * zoom)) - waveform.scrollOffset();
        CHECK(visibleRegionStart == 0);
        CHECK(visibleRegionEnd <= waveform.getWidth());
        CHECK(visibleRegionEnd - visibleRegionStart >= waveform.getWidth() - 1);
    }

    SECTION("Opening and closing offline preserves a saved hardware output")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("saved_preview_output");
        const auto path = root / "settings.json";
        pipeline::SettingsStore store;
        pipeline::SettingsData settings;
        settings.previewOutputDeviceId = "USB interface";
        REQUIRE(store.save(path, settings));
        {
            PanelHarness harness(root);
            REQUIRE(harness.workflow().preview().preferredDeviceId == settings.previewOutputDeviceId);
            harness.panel().refreshView();
            const auto &outputBox = harness.panel().settingsView().outputDeviceBox();
            REQUIRE(outputBox.getSelectedId() == 0);
            const auto chipLabelStart = outputBox.getTextWhenNothingSelected() + "  |";
            bool chipNamesUnavailableOutput = false;
            for (auto *child : harness.panel().getChildren())
            {
                if (auto *button = dynamic_cast<juce::Button *>(child); button != nullptr)
                {
                    chipNamesUnavailableOutput |= button->getButtonText().startsWith(chipLabelStart);
                }
            }
            CHECK(chipNamesUnavailableOutput);
        }
        const auto reopened = store.load(path);
        REQUIRE(reopened);
        CHECK(reopened.value().settings.previewOutputDeviceId == settings.previewOutputDeviceId);
    }

    SECTION("An output device at another rate reloads the source at that rate")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("processing_rate_reload");
        PanelHarness harness(root);
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();
        const auto &waveform = panel.importView().importFrameView();
        const auto waitForSamples = [&waveform](const int expected) {
            REQUIRE(dispatchUntil([&waveform, expected] { return waveform.sampleCount() == expected; }));
        };

        const auto source = root / "source.wav";
        const auto sourceSamples = wfcttl::tests::makeSine(kSinePeriodSamples, kSineCycles);
        REQUIRE(wfcttl::tests::writeWavSamples(source, kRecentSampleRate, sourceSamples));
        workflow.importSources({source});
        panel.refreshView();
        const auto sourceFrames = static_cast<int>(sourceSamples.size());
        waitForSamples(sourceFrames);
        REQUIRE(panel.processingSampleRate() == kRecentSampleRate);
        const auto originalSnapshot = waveform.sampleSnapshot();
        REQUIRE(originalSnapshot != nullptr);
        CHECK(originalSnapshot->size() == static_cast<size_t>(waveform.sampleCount()));
        CHECK(waveform.sampleRate() == Approx(static_cast<float>(panel.processingSampleRate())));
        REQUIRE_FALSE(panel.reloadSourceForProcessingRate());

        harness.commitSeededAnalysis();
        REQUIRE(workflow.hasDetectionResults());
        REQUIRE(workflow.applyPreviewDevice("system-default", 2.0f * kRecentSampleRate));
        REQUIRE(panel.processingSampleRate() == 2 * kRecentSampleRate);

        REQUIRE(panel.reloadSourceForProcessingRate());
        REQUIRE_FALSE(workflow.hasDetectionResults());
        REQUIRE(workflow.activeSource() == source);
        waitForSamples(2 * sourceFrames);
        REQUIRE(waveform.sampleRate() == Approx(2.0f * kRecentSampleRate));
        const auto reloadedSnapshot = waveform.sampleSnapshot();
        REQUIRE(reloadedSnapshot != nullptr);
        CHECK(reloadedSnapshot != originalSnapshot);
        CHECK(reloadedSnapshot->size() == static_cast<size_t>(waveform.sampleCount()));
        REQUIRE_FALSE(panel.reloadSourceForProcessingRate());
    }

    SECTION("A stale Import decode cannot replace the current waveform snapshot")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("stale_import_snapshot");
        PanelHarness harness(root);
        auto &panel = harness.panel();
        auto &workflow = harness.workflow();
        const auto &waveform = panel.importView().importFrameView();

        constexpr size_t kStaleSourceSampleCount = 1'500'000U;
        constexpr int kCurrentSourceSampleCount = 12'000;
        const std::vector<float> staleSamples(kStaleSourceSampleCount, 0.25f);
        const std::vector<float> currentSamples(kCurrentSourceSampleCount, -0.5f);
        const auto staleSource = root / "stale.wav";
        const auto currentSource = root / "current.wav";
        REQUIRE(wfcttl::tests::writeWavSamples(staleSource, kRecentSampleRate, staleSamples));
        REQUIRE(wfcttl::tests::writeWavSamples(currentSource, kRecentSampleRate, currentSamples));

        workflow.importSources({staleSource});
        panel.refreshView();
        workflow.importSources({currentSource});
        panel.refreshView();

        REQUIRE(dispatchUntil([&] {
            return waveform.sampleCount() == kCurrentSourceSampleCount && waveform.sampleSnapshot() != nullptr;
        }));
        const auto currentSnapshot = waveform.sampleSnapshot();
        REQUIRE(currentSnapshot != nullptr);

        const auto staleCompletionDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
        while (std::chrono::steady_clock::now() < staleCompletionDeadline)
        {
            dispatchPendingMessages();
            std::this_thread::sleep_for(kWorkerPollInterval);
        }

        CHECK(workflow.activeSource() == currentSource);
        CHECK_FALSE(workflow.lastError().has_value());
        CHECK(waveform.sampleCount() == kCurrentSourceSampleCount);
        CHECK(waveform.sampleSnapshot() == currentSnapshot);
    }
}
