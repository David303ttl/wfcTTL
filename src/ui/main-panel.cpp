// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "main-panel.h"
#include "main-panel_ui_ids.h"
#include "core/app_version.h"
#include "core/diagnostic_log.h"
#include "ui/app_editor.h"
#include "app/app_paths.h"
#include "settings_text_codec.h"
#include "ui/ui_constants.h"
#include "ui/dark_theme.h"
#include "ui/layout/layout_manager.h"
#include "ui/helpers/data_helpers.h"
#include "ui/helpers/frame_view_helpers.h"

#include "ui/tabs/import/import_model.h"
#include "ui/tabs/import/import_view.h"
#include "ui/tabs/import/import_controller.h"

#include "ui/tabs/detect/detect_model.h"
#include "ui/tabs/detect/detect_view.h"
#include "ui/tabs/detect/detect_controller.h"
#include "ui/tabs/library/library_model.h"
#include "ui/tabs/library/library_view.h"
#include "ui/tabs/library/library_controller.h"
#include "ui/tabs/export/export_model.h"
#include "ui/tabs/settings/settings_controller.h"
#include "ui/tabs/export/export_view.h"
#include "ui/tabs/export/export_controller.h"
#include "ui/workflow_ports/workflow_detect_port.h"
#include "ui/workflow_ports/workflow_export_port.h"
#include "ui/workflow_ports/workflow_import_port.h"
#include "ui/workflow_ports/workflow_library_port.h"
#include "ui/workflow_ports/workflow_persistence_port.h"
#include "ui/workflow_ports/workflow_runtime_port.h"
#include "ui/helpers/runtime_settings_persistence.h"
#include "ui/operations/analyze_operation.h"
#include "ui/operations/export_operation.h"
#include "ui/operations/reextract_operation.h"
#include "ui/operations/selection_operation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <limits>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <sstream>
#include <thread>
#include <utility>

#include "core/constants.h"
#include "core/storage_utils.h"
#include "core/string_utils.h"
#include "io/audio_file_loader.h"
#include "pipeline/stage_constants.h"

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr int kRemoveRecentMenuId = 1;
constexpr int kFirstSelectedRowIndex = 0;
constexpr juce::juce_wchar kControlCharMin = 0x20U;
constexpr juce::juce_wchar kDeleteControlChar = 0x7FU;
constexpr size_t kQueueHeadIndex = 0U;

[[nodiscard]] bool containsCaseInsensitive(const std::string &haystack, const std::string &needleLower)
{
    if (needleLower.empty())
    {
        return true;
    }
    return core::toLowerAscii(haystack).find(needleLower) != std::string::npos;
}

[[nodiscard]] WorkflowTab tabFromRecoveryLabel(const std::string &label)
{
    if (label == "detect")
    {
        return WorkflowTab::DetectAnalyze;
    }
    if (label == "library")
    {
        return WorkflowTab::CycleLibrary;
    }
    if (label == "export")
    {
        return WorkflowTab::ChainExport;
    }
    return WorkflowTab::Import;
}

}

[[nodiscard]] juce::String sanitizeListRowForPaint(const std::string &input)
{
    const auto decoded = juce::String::fromUTF8(input.data(), static_cast<int>(input.size()));
    juce::String sanitized;
    sanitized.preallocateBytes(static_cast<size_t>(decoded.getNumBytesAsUTF8()));
    for (auto it = decoded.getCharPointer(); !it.isEmpty(); ++it)
    {
        const auto ch = *it;
        if (ch == '\t' || ch < kControlCharMin || ch == kDeleteControlChar)
        {
            sanitized += ' ';
        }
        else
        {
            sanitized += ch;
        }
    }
    if (sanitized.length() > static_cast<int>(constants::kListRowMaxDisplayChars))
    {
        sanitized = sanitized.substring(0, static_cast<int>(constants::kListRowMaxDisplayChars)) + "...";
    }
    return sanitized;
}

class MainPanel::StringListModel : public juce::ListBoxModel
{
  public:
    explicit StringListModel(const std::vector<std::string> &rows, std::function<void(int)> onSelected = {},
                             std::function<void(int)> onDelete = {},
                             std::function<void(int, const juce::MouseEvent &)> onClick = {},
                             std::function<void(int)> onDoubleClick = {},
                             std::function<void(int, const juce::MouseEvent &)> onContextMenu = {})
        : rows_(rows), onSelected_(std::move(onSelected)), onDelete_(std::move(onDelete)),
          onClick_(std::move(onClick)), onDoubleClick_(std::move(onDoubleClick)),
          onContextMenu_(std::move(onContextMenu))
    {
    }

    int getNumRows() override { return static_cast<int>(rows_.size()); }

    void paintListBoxItem(int rowNumber, juce::Graphics &g, int width, int height, bool rowIsSelected) override
    {
        if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= rows_.size())
        {
            return;
        }
        if (rowIsSelected)
        {
            g.fillAll(theme::accent.withAlpha(constants::kListSelectionHighlightAlpha));
        }
        g.setColour(juce::Colours::white);
        const auto safeText = sanitizeListRowForPaint(rows_[static_cast<size_t>(rowNumber)]);
        const auto textBounds = juce::Rectangle<int>(core::constants::kUiListTextInset, 0,
                                                     juce::jmax(0, width - (core::constants::kUiListTextInset * 2)),
                                                     height);
        g.drawText(safeText, textBounds, juce::Justification::centredLeft, false);
    }

    void selectedRowsChanged(int lastRowSelected) override
    {
        if (onSelected_)
        {
            onSelected_(lastRowSelected);
        }
    }

    void listBoxItemDoubleClicked(const int row, const juce::MouseEvent &) override
    {
        if (onDoubleClick_)
        {
            onDoubleClick_(row);
        }
    }

    void listBoxItemClicked(const int row, const juce::MouseEvent &event) override
    {
        if (event.mods.isPopupMenu())
        {
            if (onContextMenu_)
            {
                onContextMenu_(row, event);
            }
            return;
        }

        if (onClick_)
        {
            onClick_(row, event);
        }
    }

    void returnKeyPressed(const int lastRowSelected) override
    {
        if (onDoubleClick_)
        {
            onDoubleClick_(lastRowSelected);
        }
    }

    void deleteKeyPressed(const int lastRowSelected) override
    {
        if (onDelete_)
        {
            onDelete_(lastRowSelected);
        }
    }

  private:
    const std::vector<std::string> &rows_;
    std::function<void(int)> onSelected_;
    std::function<void(int)> onDelete_;
    std::function<void(int, const juce::MouseEvent &)> onClick_;
    std::function<void(int)> onDoubleClick_;
    std::function<void(int, const juce::MouseEvent &)> onContextMenu_;
};

class MainPanel::WorkflowTabs : public juce::TabbedComponent
{
  public:
    explicit WorkflowTabs(MainPanel &ownerIn)
        : juce::TabbedComponent(juce::TabbedButtonBar::TabsAtTop), owner(ownerIn)
    {
    }

    void currentTabChanged(int newCurrentTabIndex, const juce::String &) override
    {
        owner.saveCurrentViewport();
        if (newCurrentTabIndex == constants::kTabIndexSettings)
        {
            owner.refreshView();
            return;
        }
        if (!owner.workflow.selectTab(owner.tabFromIndex(newCurrentTabIndex)))
        {
            owner.applyTabSelectionFromModel();
            owner.restoreCurrentViewport();
            return;
        }
        owner.restoreCurrentViewport();
        owner.refreshView();
    }

  private:
    MainPanel &owner;
};

MainPanel::MainPanel(AppEditor &editorIn, const std::filesystem::path &dataRootOverride)
    : editor(editorIn),
      appDataRoot_(dataRootOverride.empty() ? app::documentsDataRoot() : dataRootOverride),
      presetManager_(appDataRoot_ / L"presets" / L"detect")
{
    core::diagnostics::open(appDataRoot_);
    core::diagnostics::write(core::diagnostics::Level::Info, "app", std::string("start version=") + core::kAppVersion);

    previewCoordinator_ = std::make_unique<PreviewCoordinator>(
        workflow, editorIn.previewHostAudio,
        [safeThis = juce::Component::SafePointer<MainPanel>(this)](const std::string &message) {
            juce::MessageManager::callAsync([safeThis, message]() {
                if (safeThis == nullptr)
                {
                    return;
                }
                safeThis->workflow.previewDeviceDisconnected(message);
                safeThis->previewCoordinator_->refreshOutputDeviceList();
                safeThis->refreshView();
            });
        });
    workerCoordinator_ = std::make_unique<WorkerCoordinator>();

    settingsPage_ = std::make_unique<settings::SettingsPage>();
    settingsController_ = std::make_unique<settings::SettingsController>(settingsPage_->view(), *this);
    settingsController_->initialize();

    importModel_ = std::make_unique<import::ImportModel>(workflow);
    importView_ = std::make_unique<import::ImportView>();
    importController_ = std::make_unique<import::ImportController>(
        *importModel_, *importView_,
        static_cast<david303ttl::wfcTTL::ui::IWorkflowImportPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowPersistencePort &>(workflow));
    importController_->initialize();
    importModel_->onSourceChanged = [this]() {
        if (workflow.preview().active)
        {
            stopPreviewPlayback();
        }
        clearAnalysisCache();
        clearFrameViews();
        requestImportWaveformLoad();
        persistUserSettings();
        refreshView();
    };
    importModel_->onRecentFilesChanged = [this]() {
        persistUserSettings();
        refreshView();
    };
    importModel_->onQueuedFilesChanged = [this]() {
        refreshView();
    };
    importModel_->onRegionChanged = [this]() {
        syncImportRegionToFrameView();
        refreshView();
    };

    detectModel_ = std::make_unique<detect::DetectModel>(
        static_cast<david303ttl::wfcTTL::ui::IWorkflowExportPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowRuntimePort &>(workflow));
    detectView_ = std::make_unique<detect::DetectView>();
    detectController_ = std::make_unique<detect::DetectController>(
        *detectModel_, *detectView_,
        static_cast<david303ttl::wfcTTL::ui::IWorkflowDetectPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowExportPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowRuntimePort &>(workflow),
        *this, presetManager_);
    detectController_->initialize();

    libraryModel_ = std::make_unique<tabs::LibraryModel>();
    libraryView_ = std::make_unique<tabs::LibraryView>();
    libraryController_ = std::make_unique<tabs::LibraryController>(
        *libraryModel_, *libraryView_,
        static_cast<david303ttl::wfcTTL::ui::IWorkflowLibraryPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowImportPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowRuntimePort &>(workflow),
        *this);

    exportModel_ = std::make_unique<tabs::ExportModel>();
    exportView_ = std::make_unique<tabs::ExportView>();
    exportController_ = std::make_unique<tabs::ExportController>(
        *exportModel_, *exportView_,
        static_cast<david303ttl::wfcTTL::ui::IWorkflowExportPort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowRuntimePort &>(workflow),
        static_cast<david303ttl::wfcTTL::ui::IWorkflowPersistencePort &>(workflow),
        *this);

    tabs = std::make_unique<WorkflowTabs>(*this);
    addAndMakeVisible(*tabs);
    tabs->setTabBarDepth(constants::kTopBarHeight);
    tabs->addTab("1  Import", theme::surface, importView_.get(), false);
    tabs->addTab("2  Detect", theme::surface, detectView_.get(), false);
    tabs->addTab("3  Library", theme::surface, libraryView_.get(), false);
    tabs->addTab("4  Export", theme::surface, exportView_.get(), false);
    tabs->addTab("Settings", theme::surface, settingsPage_.get(), false);

    setupLists();
    setupTabContents();
    wireActions();
    loadUserSettings();
    static_cast<void>(sessionManager.beginRecoveryTracking(appDataRoot()));
    if (!sessionManager.recoveryDiagnostic().empty())
    {
        settingsStartupDiagnostics.push_back(sessionManager.recoveryDiagnostic());
    }
    if (sessionManager.hasUncleanShutdown())
    {
        workflow.showCrashNotice("session_recovery", "previous_session", "Unclean shutdown detected",
                                 sessionManager.recoveryStatePath());
        if (const auto &snapshot = sessionManager.latestRecoverySnapshot(); snapshot.has_value())
        {
            juce::MessageManager::callAsync(
                [safeThis = juce::Component::SafePointer<MainPanel>(this), recovered = *snapshot]() {
                    if (safeThis != nullptr)
                    {
                        safeThis->offerSessionRecovery(recovered);
                    }
                });
        }
    }
    requestImportWaveformLoad();
    addAndMakeVisible(focusOutline_);
    refreshView();
    startTimerHz(constants::kDetectAdvancedHelperUpdateHz);
}

MainPanel::~MainPanel()
{
    workerCoordinator_->requestWorkerCancel();
    stopTimer();
    maybePersistSessionRecoverySnapshot(true);
    sessionManager.markCleanShutdown();
    persistUserSettings(true);
    previewCoordinator_->stopPlayback();
    core::diagnostics::open({});
}

void MainPanel::paint(juce::Graphics &g)
{
    const auto panel = getLocalBounds().reduced(constants::kMainPanelOuterMargin).toFloat();
    g.setColour(theme::surface);
    g.fillRoundedRectangle(panel, constants::kMainPanelCornerRadius);
    g.setColour(theme::border);
    g.drawRoundedRectangle(panel, constants::kMainPanelCornerRadius, constants::kMainPanelBorderThickness);
}

void MainPanel::setupLists()
{
    refreshLibraryIndexData();
    syncListRows();
    auto activateRecentByRow = [this](const int selectedRow) {
        if (selectedRow < constants::kListFirstRow || static_cast<size_t>(selectedRow) >= workflow.recentFiles().size())
        {
            return;
        }

        const auto &entry = workflow.recentFiles()[static_cast<size_t>(selectedRow)];
        const auto state = workflow.runtimeState();
        if (!entry.available || entry.path == workflow.activeSource() || state == RuntimeState::Running ||
            state == RuntimeState::Canceling)
        {
            return;
        }

        std::vector<std::filesystem::path> preservedRecentOrder;
        preservedRecentOrder.reserve(workflow.recentFiles().size());
        for (const auto &recent : workflow.recentFiles())
        {
            preservedRecentOrder.push_back(recent.path);
        }

        if (workflow.preview().active)
        {
            previewCoordinator_->stopPlayback();
        }
        clearAnalysisCache();
        clearFrameViews();
        workflow.importSources({entry.path});
        requestImportWaveformLoad();
        workflow.restoreRecentFiles(preservedRecentOrder);
        importView_->setSelectedRecentIndex(selectedRow);
        persistUserSettings();
        refreshView();
    };
    recentFilesModel = std::make_unique<StringListModel>(
        recentFileRows,
        [this](const int) { refreshControlEnablement(); },
        [this](const int selectedRow) {
            if (selectedRow < constants::kListFirstRow || static_cast<size_t>(selectedRow) >= workflow.recentFiles().size())
            {
                return;
            }

            workflow.removeRecentFile(workflow.recentFiles()[static_cast<size_t>(selectedRow)].path);
            persistUserSettings();
            refreshView();
        },
        [activateRecentByRow](const int selectedRow, const juce::MouseEvent &) { activateRecentByRow(selectedRow); },
        [activateRecentByRow](const int selectedRow) { activateRecentByRow(selectedRow); },
        [this](const int row, const juce::MouseEvent &) {
            if (row < constants::kListFirstRow || static_cast<size_t>(row) >= workflow.recentFiles().size())
            {
                return;
            }

            importView_->setSelectedRecentIndex(row);
            juce::PopupMenu menu;
            menu.addItem(kRemoveRecentMenuId, "Remove from history");
            menu.showMenuAsync(
                juce::PopupMenu::Options().withTargetComponent(&importView_->recentFilesList()),
                [safeThis = juce::Component::SafePointer<MainPanel>(this),
                 path = workflow.recentFiles()[static_cast<size_t>(row)].path](const int result) {
                    if (safeThis == nullptr || result != kRemoveRecentMenuId)
                    {
                        return;
                    }
                    safeThis->workflow.removeRecentFile(path);
                    safeThis->persistUserSettings();
                    safeThis->refreshView();
                });
        });
    queuedFilesModel = std::make_unique<StringListModel>(queuedFileRows);
    libraryCyclesModel = std::make_unique<StringListModel>(
        libraryCycleRows, [this](const int selectedRow) {
            if (librarySelectionSyncInProgress)
            {
                return;
            }
            std::vector<std::string> selectedStableCycleIds;
            const auto selectedRows = libraryView_->libraryCyclesList().getSelectedRows();
            selectedStableCycleIds.reserve(static_cast<size_t>(selectedRows.size()));
            for (int i = kFirstSelectedRowIndex; i < selectedRows.size(); ++i)
            {
                const auto row = selectedRows[i];
                if (row >= constants::kListFirstRow &&
                    static_cast<size_t>(row) < libraryCycleStableKeys.size())
                {
                    selectedStableCycleIds.push_back(libraryCycleStableKeys[static_cast<size_t>(row)]);
                }
            }
            workflow.setSelectedCycleIds(selectedStableCycleIds);
            selectFocusedCycleFromLibraryRow(selectedRow);
            refreshView();
        });
    chainCyclesModel = std::make_unique<StringListModel>(chainCycleRows, [this](const int selectedRow) {
        selectFocusedCycleFromChainRow(selectedRow);
        refreshView();
    });

    importView_->setRecentFilesModel(recentFilesModel.get());
    importView_->setQueuedFilesModel(queuedFilesModel.get());
    libraryView_->libraryCyclesList().setModel(libraryCyclesModel.get());
    libraryView_->libraryCyclesList().setMultipleSelectionEnabled(true);
    libraryView_->chainList().setModel(chainCyclesModel.get());
    libraryView_->chainList().setMultipleSelectionEnabled(true);
}

void MainPanel::selectFocusedCycleFromAnalyzeRow(const int selectedRow)
{
    const auto id = WorkflowChainManager::parseCycleIdFromLabel(workflow.getCycleId(selectedRow));
    if (!id)
    {
        return;
    }

    const auto focusOriginChanged = focusedCycleOrigin != FocusedCycleOrigin::AnalyzeList;
    const auto cycleIdUnchanged = workflow.focusedCycleId() == *id;
    focusedLibraryStableKey.clear();
    focusedCycleOrigin = FocusedCycleOrigin::AnalyzeList;
    handleFocusedCycleSelection(*id);
    if (focusOriginChanged && cycleIdUnchanged)
    {
        refreshFocusedPreview();
    }
}

int MainPanel::focusedAnalyzeRow() const
{
    if (focusedCycleOrigin != FocusedCycleOrigin::AnalyzeList)
    {
        return constants::kListNoSelection;
    }

    const auto &ids = workflow.availableCycleIds();
    const auto match = std::ranges::find(ids, WorkflowChainManager::makeCycleLabel(workflow.focusedCycleId()));
    return match != ids.end() ? static_cast<int>(std::distance(ids.begin(), match)) : constants::kListNoSelection;
}

void MainPanel::selectFocusedCycleFromLibraryRow(const int selectedRow)
{
    if (selectedRow < constants::kListFirstRow || static_cast<size_t>(selectedRow) >= libraryCycleIds.size())
    {
        return;
    }
    const auto row = static_cast<size_t>(selectedRow);
    focusCycleByChainRef(row < libraryCycleStableKeys.size() ? libraryCycleStableKeys[row] : std::string{},
                         libraryCycleIds[row], FocusedCycleOrigin::LibraryList);
}

void MainPanel::selectFocusedCycleFromChainRow(const int selectedRow)
{
    if (selectedRow < constants::kListFirstRow || static_cast<size_t>(selectedRow) >= chainCycleIds.size())
    {
        return;
    }

    const auto row = static_cast<size_t>(selectedRow);
    focusCycleByChainRef(row < chainCycleRefs.size() ? chainCycleRefs[row] : std::string{}, chainCycleIds[row],
                         FocusedCycleOrigin::ChainList);
}

void MainPanel::focusCycleByChainRef(const std::string &chainRef, const int cycleId, const FocusedCycleOrigin origin)
{
    const auto libraryKey = WorkflowChainManager::isLibraryChainRef(chainRef) ? chainRef : std::string{};
    const auto audioChanged = libraryKey != focusedLibraryStableKey && workflow.focusedCycleId() == cycleId;
    focusedLibraryStableKey = libraryKey;
    focusedCycleOrigin = origin;
    handleFocusedCycleSelection(cycleId);
    if (audioChanged)
    {
        refreshFocusedPreview();
    }
}

void MainPanel::syncListRows()
{
    std::vector<std::string> nextRecentFileRows;
    nextRecentFileRows.reserve(workflow.recentFiles().size());
    for (const auto &entry : workflow.recentFiles())
    {
        std::string row;
        if (entry.path == workflow.activeSource())
        {
            row += "[ACTIVE] ";
        }
        row += core::storage::pathToUtf8(entry.path);
        if (!entry.available)
        {
            row += constants::kUnavailableFileSuffix;
        }
        nextRecentFileRows.push_back(std::move(row));
    }

    std::vector<std::string> nextQueuedFileRows;
    nextQueuedFileRows.reserve(workflow.queuedSources().size());
    for (size_t index = 0; index < workflow.queuedSources().size(); ++index)
    {
        const auto queuedUtf8 = core::storage::pathToUtf8(workflow.queuedSources()[index]);
        if (index == kQueueHeadIndex)
        {
            nextQueuedFileRows.push_back("[HEAD] " + queuedUtf8);
        }
        else
        {
            nextQueuedFileRows.push_back(queuedUtf8);
        }
    }
    const auto &analyzeCycleLabels = workflow.availableCycleIds();
    std::vector<std::string> nextLibraryCycleRows;
    std::vector<int> nextLibraryCycleIds;
    std::vector<std::string> nextLibraryCycleStableKeys;
    if (!libraryController_->showingDetection())
    {
        const auto searchQueryLower =
            libraryModel_ != nullptr ? core::toLowerAscii(libraryModel_->searchQuery()) : std::string{};
        std::vector<const pipeline::LibraryIndexEntry *> displayEntries;
        std::vector<std::string> sourceNames;
        displayEntries.reserve(libraryIndex.entries.size());
        sourceNames.reserve(libraryIndex.entries.size());
        for (const auto &entry : libraryIndex.entries)
        {
            if (!libraryController_->includes(entry.groupId) || !libraryModel_->matchesFilters(entry))
                continue;
            if (!searchQueryLower.empty())
            {
                const auto sourceName = core::storage::pathToUtf8(core::storage::pathFromUtf8(entry.sourceFile).filename());
                const auto cycleIdText = std::to_string(entry.cycleId);
                auto matches = containsCaseInsensitive(entry.collectionName, searchQueryLower) ||
                               containsCaseInsensitive(entry.stableCycleKey, searchQueryLower) ||
                               containsCaseInsensitive(sourceName, searchQueryLower) ||
                               containsCaseInsensitive(cycleIdText, searchQueryLower) ||
                               containsCaseInsensitive(entry.displayName, searchQueryLower);
                for (const auto &tag : entry.tags)
                {
                    matches = matches || containsCaseInsensitive(tag, searchQueryLower);
                }
                if (!matches)
                {
                    continue;
                }
            }
            displayEntries.push_back(&entry);
        }
        libraryController_->filterPool(displayEntries);
        for (const auto *entry : displayEntries)
        {
            sourceNames.push_back(core::storage::pathToUtf8(core::storage::pathFromUtf8(entry->sourceFile).filename()));
        }

        std::vector<size_t> sortedOrder(displayEntries.size());
        std::iota(sortedOrder.begin(), sortedOrder.end(), 0U);
        if (selectedLibrarySortMode == ChainSortMode::SourceAscending ||
            selectedLibrarySortMode == ChainSortMode::SourceDescending)
        {
            const auto ascending = selectedLibrarySortMode == ChainSortMode::SourceAscending;
            std::stable_sort(sortedOrder.begin(), sortedOrder.end(),
                             [&displayEntries, &sourceNames, ascending](const size_t lhs, const size_t rhs) {
                                 const auto sourceCmp = compareNaturalSort(sourceNames[lhs], sourceNames[rhs]);
                                 if (sourceCmp != 0)
                                 {
                                     return ascending ? sourceCmp < 0 : sourceCmp > 0;
                                 }
                                 if (displayEntries[lhs]->groupId != displayEntries[rhs]->groupId)
                                 {
                                     return displayEntries[lhs]->groupId < displayEntries[rhs]->groupId;
                                 }
                                 return displayEntries[lhs]->cycleId < displayEntries[rhs]->cycleId;
                             });
        }
        else
        {
            std::vector<int> sortableCycleIds;
            std::vector<std::optional<ChainCycleSortFeatures>> sortableFeatures;
            sortableCycleIds.reserve(displayEntries.size());
            sortableFeatures.reserve(displayEntries.size());
            for (const auto *entry : displayEntries)
            {
                sortableCycleIds.push_back(entry->cycleId);
                sortableFeatures.emplace_back(ChainCycleSortFeatures{entry->spectralCentroidHz, entry->f0Hz, entry->rms});
            }
            sortedOrder = makeSortedCycleOrder(sortableCycleIds, selectedLibrarySortMode, sortableFeatures);
        }

        nextLibraryCycleRows.reserve(displayEntries.size());
        nextLibraryCycleIds.reserve(displayEntries.size());
        nextLibraryCycleStableKeys.reserve(displayEntries.size());
        for (const auto orderedIndex : sortedOrder)
        {
            const auto &entry = *displayEntries[orderedIndex];
            auto row = entry.collectionName + " | " + sourceNames[orderedIndex] + " | " +
                       formatCycleDisplayLabel(CycleDisplayFeatures{entry.cycleId, entry.spectralCentroidHz, entry.f0Hz,
                                                                    entry.rms});
            if (!entry.displayName.empty())
            {
                row = entry.displayName + " | " + row;
            }
            nextLibraryCycleRows.push_back(std::move(row));
            nextLibraryCycleIds.push_back(entry.cycleId);
            nextLibraryCycleStableKeys.push_back(entry.stableCycleKey);
        }
    }
    else
    {
        nextLibraryCycleRows.reserve(analyzeCycleLabels.size());
        nextLibraryCycleIds.reserve(analyzeCycleLabels.size());
        nextLibraryCycleStableKeys.reserve(analyzeCycleLabels.size());
        for (const auto &cycleLabel : analyzeCycleLabels)
        {
            const auto cycleId = parseCycleId(cycleLabel);
            if (!cycleId.has_value() || *cycleId < core::constants::kMinValidCycleId)
            {
                continue;
            }

            const auto features = resolveCycleDisplayFeatures(*cycleId)
                                      .value_or(CycleDisplayFeatures{*cycleId, std::nullopt, std::nullopt, std::nullopt});
            auto row = "Detected | " + formatCycleDisplayLabel(features);
            if (!libraryModel_->searchQuery().empty() &&
                !containsCaseInsensitive(row, core::toLowerAscii(libraryModel_->searchQuery())))
                continue;
            nextLibraryCycleRows.push_back(std::move(row));
            nextLibraryCycleIds.push_back(*cycleId);
            nextLibraryCycleStableKeys.push_back(cycleLabel);
        }
    }

    std::vector<std::string> nextChainCycleRows;
    std::vector<int> nextChainCycleIds;
    std::vector<std::string> nextChainCycleRefs;
    nextChainCycleRows.reserve(workflow.chainCycleIds().size());
    nextChainCycleIds.reserve(workflow.chainCycleIds().size());
    nextChainCycleRefs.reserve(workflow.chainCycleIds().size());
    for (const auto &label : workflow.chainCycleIds())
    {
        const auto cycleId = WorkflowChainManager::chainRefCycleId(label);
        if (!cycleId.has_value() || *cycleId < core::constants::kMinValidCycleId)
        {
            nextChainCycleRows.push_back(std::string(constants::kInvalidCycleRowPrefix) + label);
            nextChainCycleIds.push_back(constants::kListNoSelection);
            nextChainCycleRefs.push_back(label);
            continue;
        }
        const auto resolved = helpers::DataHelpers::resolveChainRefDisplayFeatures(*this, label);
        auto row = formatCycleDisplayLabel(
            resolved.has_value()
                ? CycleDisplayFeatures{resolved->cycleId, resolved->centroidHz, resolved->f0Hz, resolved->rms}
                : CycleDisplayFeatures{*cycleId, std::nullopt, std::nullopt, std::nullopt});
        if (WorkflowChainManager::isLibraryChainRef(label))
        {
            const auto *entry = hasLibraryIndex ? pipeline::findLibraryEntry(libraryIndex, label) : nullptr;
            const auto source =
                entry != nullptr
                    ? core::storage::pathToUtf8(core::storage::pathFromUtf8(entry->sourceFile).filename())
                    : std::string(constants::kInvalidCycleRowPrefix) + label;
            row = (entry ? entry->collectionName : "Library") + " | " + source + " | " + row;
        }
        nextChainCycleRows.push_back(std::move(row));
        nextChainCycleIds.push_back(*cycleId);
        nextChainCycleRefs.push_back(label);
    }

    const bool rowsChanged = nextRecentFileRows != recentFileRows ||
                             nextQueuedFileRows != queuedFileRows ||
                             nextLibraryCycleRows != libraryCycleRows ||
                             nextLibraryCycleIds != libraryCycleIds ||
                             nextLibraryCycleStableKeys != libraryCycleStableKeys ||
                             nextChainCycleRows != chainCycleRows ||
                             nextChainCycleIds != chainCycleIds ||
                             nextChainCycleRefs != chainCycleRefs;
    if (rowsChanged)
    {
        recentFileRows = std::move(nextRecentFileRows);
        queuedFileRows = std::move(nextQueuedFileRows);
        libraryCycleRows = std::move(nextLibraryCycleRows);
        libraryCycleIds = std::move(nextLibraryCycleIds);
        libraryCycleStableKeys = std::move(nextLibraryCycleStableKeys);
        chainCycleRows = std::move(nextChainCycleRows);
        chainCycleIds = std::move(nextChainCycleIds);
        chainCycleRefs = std::move(nextChainCycleRefs);
        ++listRowsRevision;
    }
}

void MainPanel::setupTabContents()
{
    auto setupLabel = [](juce::Label &label) {
        label.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(constants::kDefaultLabelAlpha));
        label.setJustificationType(juce::Justification::topLeft);
    };

    for (auto *label : {&detectView_->detectStatus(), &exportView_->statusLabel(), &globalStatus, &detailStatus,
                        &libraryView_->libraryCyclesListLabel(),
                        &libraryView_->libraryChainListLabel(), &libraryView_->targetFrameLabel(),
                        &exportView_->exportPathInfoLabel(),
                        &libraryView_->metadataLabel(), &libraryView_->filterPresetLabel(), &detectView_->detectSharedSettingsHint(),
                        &detectView_->detectAdvancedTierHint(), &detectView_->detectTargetFrameInfo(),
                        &exportView_->sharedSettingsHintLabel(), &exportView_->advancedTierHintLabel()})
    {
        setupLabel(*label);
    }

    addAndMakeVisible(globalStatus);
    addAndMakeVisible(detailStatus);
    dismissErrorButton.setButtonText("Dismiss Error");
    dismissErrorButton.setTooltip("Remove the error message. Every action stays available while it is shown.");
    addChildComponent(dismissErrorButton);
    cancelOperationButton.setButtonText("Cancel Operation");
    cancelOperationButton.setTooltip("Stop the running operation and keep the previous results.");
    addChildComponent(cancelOperationButton);
    exitAppButton.setButtonText("Exit App");
    exitAppButton.setTooltip("Save settings and close wfcTTL.");
    addAndMakeVisible(exitAppButton);
    deviceChipButton.setTooltip("Output device and the rate sources are analysed at. Opens Settings.");
    addAndMakeVisible(deviceChipButton);
}

void MainPanel::wireActions()
{
    if (libraryController_ != nullptr)
    {
        libraryController_->initialize();
    }
    if (exportController_ != nullptr)
    {
        exportController_->initialize();
    }

    const auto applyTargetCountChange = [this](const int requestedTargetCount) {
        if (requestedTargetCount < core::constants::kMinValidCycleId)
        {
            refreshView();
            return;
        }

        const auto previousTargetCount = workflow.selectionSettings().targetCount;
        if (requestedTargetCount == previousTargetCount)
        {
            refreshView();
            return;
        }

        const auto chainSize = static_cast<int>(workflow.chainCycleIds().size());
        if (chainSize >= core::constants::kMinValidCycleId && chainSize < requestedTargetCount)
        {
            const auto delta = requestedTargetCount - chainSize;
            std::ostringstream detail;
            detail << "Changing target from " << previousTargetCount << " to " << requestedTargetCount
                   << " leaves the export chain with " << chainSize << " of " << requestedTargetCount
                   << " cycles. Run Auto-Pick or Generate Chain Set, or add " << delta
                   << (delta == constants::kSingleCycleDelta ? constants::kSingleCycleLabel : constants::kMultipleCyclesLabel)
                   << "before exporting.";
            const auto confirmed = juce::AlertWindow::showOkCancelBox(
                juce::AlertWindow::WarningIcon,
                constants::kTargetChangeDialogTitle,
                detail.str(),
                constants::kTargetChangeDialogApplyLabel,
                constants::kTargetChangeDialogCancelLabel,
                nullptr,
                nullptr);
            if (!confirmed)
            {
                refreshView();
                return;
            }
        }

        auto settings = workflow.selectionSettings();
        settings.targetCount = requestedTargetCount;
        static_cast<void>(workflow.setSelectionSettings(settings));
        persistUserSettings();
        refreshView();
    };
    exportView_->targetFrameBox().onChange = [this, applyTargetCountChange]() {
        applyTargetCountChange(exportView_->targetFrameBox().getSelectedId());
    };
    libraryView_->targetFrameBox().onChange = [this, applyTargetCountChange]() {
        applyTargetCountChange(libraryView_->targetFrameBox().getSelectedId());
    };
    dismissErrorButton.onClick = [this]() {
        workflow.dismissError();
        if (workflow.currentTab() == WorkflowTab::ChainExport && !workflow.canEnterTab(WorkflowTab::ChainExport))
        {
            if (workflow.canEnterTab(WorkflowTab::DetectAnalyze))
            {
                static_cast<void>(workflow.selectTab(WorkflowTab::DetectAnalyze));
            }
            else
            {
                static_cast<void>(workflow.selectTab(WorkflowTab::Import));
            }
        }
        refreshView();
    };
    cancelOperationButton.onClick = [this]() {
        workflow.requestCancel();
        requestWorkerCancel();
        refreshView();
    };
    exitAppButton.onClick = [this]() { editor.requestQuit(); };
    deviceChipButton.onClick = [this]() { showSettingsTab(); };
}

void MainPanel::resized()
{
    focusOutline_.setBounds(getLocalBounds());
    auto area = getLocalBounds().reduced(constants::kMainPanelOuterMargin + constants::kMainPanelContentInset);
    auto footer = area.removeFromBottom(core::constants::kUiLayoutFooterHeight);
    tabs->setBounds(area);
    deviceChipButton.setBounds(area.withHeight(constants::kTopBarHeight)
                                   .removeFromRight(constants::kDeviceChipWidth)
                                   .reduced(0, constants::kDeviceChipInset));
    globalStatus.setBounds(footer.removeFromTop(core::constants::kUiLayoutGlobalStatusHeight));
    auto detailRow = footer;
    exitAppButton.setBounds(
        detailRow.removeFromRight(std::min(constants::kFooterExitButtonWidth, detailRow.getWidth())));
    detailRow.removeFromRight(core::constants::kUiLayoutGap);
    dismissErrorButton.setBounds(
        detailRow.removeFromRight(std::min(constants::kFooterErrorButtonWidth, detailRow.getWidth())));
    cancelOperationButton.setBounds(dismissErrorButton.getBounds());
    detailRow.removeFromRight(core::constants::kUiLayoutGap);
    detailStatus.setBounds(detailRow);

}

bool MainPanel::handleShortcut(const ShortcutAction action)
{
    if (!workflow.isActionEnabled(action))
    {
        if (action == ShortcutAction::Cancel && workflow.runtimeState() == RuntimeState::Running)
        {
            exportView_->cancelButton().triggerClick();
            return true;
        }
        return false;
    }

    switch (action)
    {
    case ShortcutAction::ImportFiles:
        importView_->triggerImportSourceClick();
        return true;
    case ShortcutAction::Analyze:
        detectView_->analyzeButton().triggerClick();
        return true;
    case ShortcutAction::Cancel:
        exportView_->cancelButton().triggerClick();
        return true;
    case ShortcutAction::TogglePreview:
        detectView_->previewButton().triggerClick();
        return true;
    case ShortcutAction::Export:
        exportView_->exportButton().triggerClick();
        return true;
    case ShortcutAction::Repick:
        detectView_->repickButton().triggerClick();
        return true;
    case ShortcutAction::GenerateChainSet:
        detectView_->generateChainSetButton().triggerClick();
        return true;
    case ShortcutAction::Undo:
        applyWorkflowHistory(false);
        return true;
    case ShortcutAction::Redo:
        applyWorkflowHistory(true);
        return true;
    case ShortcutAction::OpenDeviceSettings:
        showSettingsTab();
        settingsView().outputDeviceBox().showPopup();
        return true;
    case ShortcutAction::ZoomIn:
    case ShortcutAction::ZoomOut:
        return zoomCurrentFrameView(action == ShortcutAction::ZoomIn);
    case ShortcutAction::IncludeCycle:
    case ShortcutAction::ExcludeCycle:
    {
        const auto row = detectView_->selectedCycleIndex();
        if (workflow.currentTab() != WorkflowTab::DetectAnalyze || row < 0 || !detectView_->onSetCycleQualityClicked)
        {
            return false;
        }
        detectView_->onSetCycleQualityClicked(row, action == ShortcutAction::IncludeCycle);
        return true;
    }
    case ShortcutAction::ShowImportTab:
        return showTabFromShortcut(WorkflowTab::Import);
    case ShortcutAction::ShowDetectTab:
        return showTabFromShortcut(WorkflowTab::DetectAnalyze);
    case ShortcutAction::ShowLibraryTab:
        return showTabFromShortcut(WorkflowTab::CycleLibrary);
    case ShortcutAction::ShowExportTab:
        return showTabFromShortcut(WorkflowTab::ChainExport);
    case ShortcutAction::SelectAllCycles:
        if (workflow.currentTab() != WorkflowTab::CycleLibrary)
        {
            return false;
        }
        libraryView_->selectAllCycles();
        return true;
    case ShortcutAction::None:
        break;
    }

    return false;
}

void MainPanel::offerSessionRecovery(const app::RecoverySnapshot &snapshot)
{
    juce::AlertWindow::showOkCancelBox(
        juce::AlertWindow::QuestionIcon, "Restore previous session?",
        "wfcTTL did not shut down cleanly. Restore the source, chain and settings saved before it stopped, "
        "or discard them and start empty?\n\nEnter restores, Escape discards.",
        "Restore", "Discard", this,
        juce::ModalCallbackFunction::create(
            [safeThis = juce::Component::SafePointer<MainPanel>(this), snapshot](const int result) {
                if (safeThis != nullptr)
                {
                    safeThis->resolveSessionRecovery(snapshot, result != 0);
                }
            }));
}

void MainPanel::resolveSessionRecovery(const app::RecoverySnapshot &snapshot, const bool restore)
{
    core::diagnostics::write(core::diagnostics::Level::Info, "session",
                             restore ? "recovery restored" : "recovery discarded");
    if (!restore)
    {
        return;
    }

    std::error_code sourceError;
    if (!snapshot.activeSource.empty() && std::filesystem::exists(snapshot.activeSource, sourceError))
    {
        workflow.importSources({snapshot.activeSource});
    }

    auto selectionSettings = workflow.selectionSettings();
    selectionSettings.targetCount =
        std::max(core::constants::kMinValidCycleId, snapshot.targetFrameCount);
    static_cast<void>(workflow.setSelectionSettings(selectionSettings));

    auto exportSettings = workflow.exportSettings();
    if (core::constants::isSupportedExportFrameLength(snapshot.frameLength, exportSettings.sampleRate))
    {
        exportSettings.frameLength = snapshot.frameLength;
        static_cast<void>(workflow.setExportSettings(exportSettings));
    }

    while (!workflow.chainCycleIds().empty())
    {
        static_cast<void>(workflow.deleteChainIndex(0));
    }
    for (const auto &chainRef : snapshot.chainRefs)
    {
        static_cast<void>(workflow.addCycleToChain(chainRef));
    }

    static_cast<void>(workflow.selectTab(tabFromRecoveryLabel(snapshot.currentTab)));

    if (!snapshot.activeSource.empty())
    {
        workflow.restorePerFileWorkflowStateForSessionRecovery(
            snapshot.activeSource, snapshot.workingRegion);
    }
    requestImportWaveformLoad();
    refreshView();
}

bool MainPanel::zoomCurrentFrameView(const bool zoomIn)
{
    switch (workflow.currentTab())
    {
    case WorkflowTab::Import:
        importView_->importFrameView().zoomStep(zoomIn);
        return true;
    case WorkflowTab::DetectAnalyze:
        detectView_->detectFrameView().zoomStep(zoomIn);
        return true;
    case WorkflowTab::CycleLibrary:
    case WorkflowTab::ChainExport:
        break;
    }
    return false;
}

bool MainPanel::showTabFromShortcut(const WorkflowTab tab)
{
    if (!workflow.canEnterTab(tab))
    {
        return false;
    }
    tabs->setCurrentTabIndex(tabToIndex(tab));
    return true;
}

bool MainPanel::handleKeyPress(const juce::KeyPress &key)
{
    const auto action = workflow.resolveShortcut(key.getModifiers().isCtrlDown(), key.getModifiers().isShiftDown(),
                                                 dynamic_cast<juce::TextEditor *>(
                                                     juce::Component::getCurrentlyFocusedComponent()) != nullptr,
                                                 key.getKeyCode());
    return handleShortcut(action);
}

void MainPanel::showSettingsTab()
{
    tabs->setCurrentTabIndex(constants::kTabIndexSettings);
}

void MainPanel::updateTabAvailability()
{
    auto &tabBar = tabs->getTabbedButtonBar();
    for (int index = 0; index < tabBar.getNumTabs(); ++index)
    {
        if (index == constants::kTabIndexSettings)
        {
            continue;
        }
        if (auto *tab = tabBar.getTabButton(index))
        {
            tab->setEnabled(workflow.canEnterTab(tabFromIndex(index)));
        }
    }
}

void MainPanel::applyTabSelectionFromModel()
{
    const auto desiredIndex = tabToIndex(workflow.currentTab());
    if (tabs->getCurrentTabIndex() == desiredIndex || tabs->getCurrentTabIndex() == constants::kTabIndexSettings)
    {
        return;
    }

    saveCurrentViewport();
    tabs->setCurrentTabIndex(desiredIndex, juce::dontSendNotification);
    restoreCurrentViewport();
}

WorkflowTab MainPanel::tabFromIndex(const int index) noexcept
{
    switch (index)
    {
    case constants::kTabIndexImport:
        return WorkflowTab::Import;
    case constants::kTabIndexDetectAnalyze:
        return WorkflowTab::DetectAnalyze;
    case constants::kTabIndexCycleLibrary:
        return WorkflowTab::CycleLibrary;
    case constants::kTabIndexChainExport:
        return WorkflowTab::ChainExport;
    default:
        return WorkflowTab::Import;
    }
}

int MainPanel::tabToIndex(const WorkflowTab tab) noexcept
{
    switch (tab)
    {
    case WorkflowTab::Import:
        return constants::kTabIndexImport;
    case WorkflowTab::DetectAnalyze:
        return constants::kTabIndexDetectAnalyze;
    case WorkflowTab::CycleLibrary:
        return constants::kTabIndexCycleLibrary;
    case WorkflowTab::ChainExport:
        return constants::kTabIndexChainExport;
    }

    return constants::kTabIndexImport;
}
}

