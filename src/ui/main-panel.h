// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_MAIN_PANEL_H
#define DAVID303TTL_WFCTTL_UI_MAIN_PANEL_H

#include <functional>
#include <mutex>
#include <memory>
#include <optional>
#include <chrono>
#include <filesystem>
#include <unordered_map>
#include <string_view>
#include <utility>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "app/session_manager.h"
#include "app/preset_manager.h"
#include "core/audio_buffer.h"
#include "core/id_generator.h"
#include "core/result.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "pipeline/library_index.h"
#include "pipeline/command_context.h"
#include "pipeline/settings.h"
#include "selection/selector.h"
#include "ui/focus_outline.h"
#include "ui/frame_view.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/preview_coordinator.h"
#include "ui/worker_coordinator.h"
#include "ui/workflow_model.h"
#include "ui/tabs/import/import_view.h"
#include "ui/tabs/detect/detect_view.h"
#include "ui/tabs/library/library_view.h"
#include "ui/tabs/export/export_view.h"
#include "ui/tabs/settings/settings_view.h"

namespace david303ttl::wfcTTL::ui {
struct AppEditor;
namespace operations {
class OperationCompletion;
}
namespace helpers {
struct DataHelpers;
struct FrameViewHelpers;
struct RuntimeSettingsPersistence;
}
namespace tabs {
class LibraryModel;
class LibraryController;
class ExportModel;
class ExportView;
class ExportController;
}
namespace import {
class ImportModel;
class ImportView;
class ImportController;
}
namespace settings {
class SettingsController;
}
namespace detect {
class DetectModel;
class DetectView;
class DetectController;
}
struct MainPanel : juce::Component, private juce::Timer
{
    static constexpr uint64_t kInitialListRowsRevision = 1;
    static constexpr uint64_t kNoAppliedListRowsRevision = 0;
    static constexpr int kNoScopedCycleId = -1;
    static constexpr int kNoLoadedCycleId = -1;
    static constexpr int kInvalidCycleId = -1;
    static constexpr uint64_t kInitialImportWaveformLoadToken = 0;


    MainPanel(AppEditor &, const std::filesystem::path &dataRootOverride);
    ~MainPanel() override;
    void paint(juce::Graphics &g) override;
    void resized() override;
    bool handleKeyPress(const juce::KeyPress &key);
    bool handleShortcut(ShortcutAction action);
    bool zoomCurrentFrameView(bool zoomIn);
    bool showTabFromShortcut(WorkflowTab tab);
    void offerSessionRecovery(const app::RecoverySnapshot &snapshot);
    void resolveSessionRecovery(const app::RecoverySnapshot &snapshot, bool restore);
    [[nodiscard]] int processingSampleRate() const noexcept;
    bool reloadSourceForProcessingRate();
    import::ImportView &importView() { return *importView_; }
    detect::DetectView &detectView() { return *detectView_; }
    tabs::LibraryView &libraryView() { return *libraryView_; }
    tabs::ExportView &exportView() { return *exportView_; }
    settings::SettingsView &settingsView() { return settingsPage_->view(); }
    void showSettingsTab();
    const detect::DetectView &detectView() const { return *detectView_; }
    const tabs::LibraryView &libraryView() const { return *libraryView_; }
    const tabs::ExportView &exportView() const { return *exportView_; }

    enum class FocusedCycleOrigin
    {
        Unknown,
        AnalyzeList,
        LibraryList,
        ChainList
    };

    std::vector<std::string> &libraryCycleStableKeysData() { return libraryCycleStableKeys; }
    std::string &focusedLibraryStableKeyData() { return focusedLibraryStableKey; }
    ChainSortMode &selectedLibrarySortModeState() { return selectedLibrarySortMode; }
    ChainSortMode &selectedChainSortModeState() { return selectedChainSortMode; }

    std::filesystem::path &lastSuccessfulExportDirData() { return lastSuccessfulExportDir; }

    bool hasLibraryIndexState() const { return hasLibraryIndex; }
    pipeline::LibraryIndex &libraryIndexData() { return libraryIndex; }
    const pipeline::LibraryIndex &libraryIndexData() const { return libraryIndex; }
    int lastLibraryLoadedCycleIdState() const { return lastLibraryLoadedCycleId; }
    std::filesystem::path &lastLibraryLoadedCyclePathData() { return lastLibraryLoadedCyclePath; }
    std::shared_ptr<const std::vector<float>> &lastLibraryLoadedSamplesData() { return lastLibraryLoadedSamples; }
    int &lastLibraryLoadedSampleRateState() { return lastLibraryLoadedSampleRate; }
    FocusedCycleOrigin focusedCycleOriginState() const { return focusedCycleOrigin; }
    void setLastLibraryLoadedCycleId(int id) { lastLibraryLoadedCycleId = id; }
    void setLastLibraryLoadedCyclePath(const std::filesystem::path &path) { lastLibraryLoadedCyclePath = path; }
    void setLastLibraryLoadedSamples(std::shared_ptr<const std::vector<float>> samples)
    {
        lastLibraryLoadedSamples = std::move(samples);
    }
    void setLastLibraryLoadedSampleRate(int rate) { lastLibraryLoadedSampleRate = rate; }

    bool detectBoundaryEditModeEnabledState() const { return detectBoundaryEditModeEnabled; }
    bool detectBoundarySnapToZeroCrossingEnabledState() const { return detectBoundarySnapToZeroCrossingEnabled; }
    void setDetectBoundaryEditModeEnabled(bool enabled) { detectBoundaryEditModeEnabled = enabled; }
    void setDetectBoundarySnapToZeroCrossingEnabled(bool enabled) { detectBoundarySnapToZeroCrossingEnabled = enabled; }
    int &lastDetectScopeCycleIdState() { return lastDetectScopeCycleId; }
    std::filesystem::path &lastDetectScopeSourcePathData() { return lastDetectScopeSourcePath; }
    int &lastLibraryScopeCycleIdState() { return lastLibraryScopeCycleId; }
    std::filesystem::path &lastLibraryScopeSourcePathData() { return lastLibraryScopeSourcePath; }
    std::string &lastExportFrameViewSignatureData() { return lastExportFrameViewSignature; }

    [[nodiscard]] const std::filesystem::path &appDataRoot() const noexcept { return appDataRoot_; }
    std::vector<std::string> &settingsStartupDiagnosticsData() { return settingsStartupDiagnostics; }
    std::vector<pipeline::LibraryFilterPreset> &libraryFilterPresetsData() { return libraryFilterPresets_; }
    std::filesystem::path &libraryFolderSettingData() { return libraryFolderSetting_; }
    std::filesystem::path &exportFolderSettingData() { return exportFolderSetting_; }
    std::chrono::steady_clock::time_point lastSettingsPersistAtState() const { return lastSettingsPersistAt; }
    void setLastSettingsPersistAt(std::chrono::steady_clock::time_point time) { lastSettingsPersistAt = time; }

    PreviewCoordinator *previewCoordinator() const { return previewCoordinator_.get(); }
    WorkerCoordinator *workerCoordinator() const { return workerCoordinator_.get(); }
    WorkflowModel &workflowModel() { return workflow; }
    const WorkflowModel &workflowModel() const { return workflow; }

    void refreshView();
    void runExportOperation();
    void runSaveCyclesOperation(bool saveView = false);
    [[nodiscard]] int selectedChainIndex() const;
    [[nodiscard]] WorkerCoordinator::AnalysisCachePtr currentAnalysisCache() const;
    [[nodiscard]] std::unordered_map<std::string, ChainCycleSortFeatures> buildChainSortFeatureMap() const;
    [[nodiscard]] const std::filesystem::path &libraryFolder() const noexcept { return libraryFolderSetting_; }
    [[nodiscard]] const std::filesystem::path &exportFolder() const noexcept { return exportFolderSetting_; }
    bool setLibraryFolder(const std::filesystem::path &folder);
    bool setExportFolder(const std::filesystem::path &folder);
    [[nodiscard]] bool saveLibraryCycleMetadata(const std::string &key, std::string displayName,
                                                std::vector<std::string> tags);
    [[nodiscard]] bool renameLibraryCycles(const std::vector<std::string> &keys, const std::string &prefix);
    void chooseFolder(const juce::String &title, const std::filesystem::path &current,
                      std::function<void(const std::filesystem::path &)> onChosen);
    void persistUserSettings(bool force = false);
    bool startPreviewPlayback();
    void stopPreviewPlayback();
    void applyWorkflowHistory(bool redo);
    void selectFocusedCycleFromAnalyzeRow(int selectedRow);
    void selectFocusedCycleFromLibraryRow(int selectedRow);
    void clearAnalysisCache();
    void clearFrameViews();
    void requestImportWaveformLoad();
    void syncImportRegionToFrameView();
    void refreshLibraryIndexData();
    void requestWorkerCancel();
    void maybePersistSessionRecoverySnapshot(bool force);

  private:
    friend class detect::DetectController;
    friend class settings::SettingsController;
    friend class tabs::LibraryController;
    friend class tabs::ExportController;

    FocusOutline focusOutline_;

    [[nodiscard]] int focusedAnalyzeRow() const;
    void refreshFocusedPreview();
    void refreshWorkerProgressStatus();
    [[nodiscard]] std::string statusDetailWithProgress() const;
    operations::WorkerProgressCallback workerProgressCallback();
    [[nodiscard]] bool beginWorkerOperation(WorkerOperation operation);
    void failWorkerOperationStart(WorkerOperation operation);
    void startWorkerOperation(std::shared_ptr<operations::IOperation> operation, uint64_t runToken,
                              std::string stage, float progress, std::string_view message);
    operations::OperationCompletion operationCompletion();
    void applyLibraryIndexResult(core::Result<pipeline::LibraryIndex> refreshed);

    class WorkflowTabs;
    class StringListModel;

    AppEditor &editor;
    const std::filesystem::path appDataRoot_;
    WorkflowModel workflow;
    std::unique_ptr<WorkflowTabs> tabs;

    std::unique_ptr<import::ImportModel> importModel_;
    std::unique_ptr<import::ImportView> importView_;
    std::unique_ptr<import::ImportController> importController_;

    std::unique_ptr<detect::DetectModel> detectModel_;
    std::unique_ptr<detect::DetectView> detectView_;
    std::unique_ptr<detect::DetectController> detectController_;

    std::unique_ptr<tabs::LibraryModel> libraryModel_;
    std::unique_ptr<tabs::LibraryView> libraryView_;
    std::unique_ptr<tabs::LibraryController> libraryController_;

    std::unique_ptr<tabs::ExportModel> exportModel_;
    std::unique_ptr<tabs::ExportView> exportView_;
    std::unique_ptr<tabs::ExportController> exportController_;

    std::unique_ptr<settings::SettingsPage> settingsPage_;
    std::unique_ptr<settings::SettingsController> settingsController_;

    juce::Label globalStatus;
    juce::Label detailStatus;
    juce::TextButton dismissErrorButton;
    juce::TextButton cancelOperationButton;
    juce::TextButton exitAppButton;
    juce::TextButton deviceChipButton;

    std::unique_ptr<StringListModel> recentFilesModel;
    std::unique_ptr<StringListModel> queuedFilesModel;
    std::unique_ptr<StringListModel> libraryCyclesModel;
    std::unique_ptr<StringListModel> chainCyclesModel;
    std::unique_ptr<juce::FileChooser> folderChooser;
    std::vector<std::string> recentFileRows;
    std::vector<std::string> queuedFileRows;
    std::vector<std::string> libraryCycleRows;
    std::vector<int> libraryCycleIds;
    std::vector<std::string> libraryCycleStableKeys;
    std::vector<std::string> chainCycleRows;
    std::vector<int> chainCycleIds;
    std::vector<std::string> chainCycleRefs;
    uint64_t listRowsRevision{kInitialListRowsRevision};
    uint64_t lastAppliedListRowsRevision{kNoAppliedListRowsRevision};
    pipeline::LibraryIndex libraryIndex;
    bool hasLibraryIndex{false};
    std::filesystem::path libraryFolderSetting_;
    std::filesystem::path exportFolderSetting_;
    std::vector<pipeline::LibraryFilterPreset> libraryFilterPresets_;
    std::vector<std::string> settingsStartupDiagnostics;
    using AnalysisCache = operations::AnalysisData;
    using CycleSourceItem = operations::CycleSourceItem;
    using CycleSourceSnapshot = operations::CycleSourceSnapshot;
    app::SessionManager sessionManager;
    core::IdGenerator exportIdGenerator_;
    app::PresetManager presetManager_;
    std::unique_ptr<PreviewCoordinator> previewCoordinator_;
    std::unique_ptr<WorkerCoordinator> workerCoordinator_;
    bool refreshViewInProgress{false};
    juce::String lastDiagnosticsText;
    int lastDetectScopeCycleId{kNoScopedCycleId};
    std::filesystem::path lastDetectScopeSourcePath;
    int lastLibraryScopeCycleId{kNoScopedCycleId};
    std::filesystem::path lastLibraryScopeSourcePath;
    std::string focusedLibraryStableKey;
    FocusedCycleOrigin focusedCycleOrigin{FocusedCycleOrigin::Unknown};
    int lastLibraryLoadedCycleId{kNoLoadedCycleId};
    std::filesystem::path lastLibraryLoadedCyclePath;
    std::shared_ptr<const std::vector<float>> lastLibraryLoadedSamples;
    int lastLibraryLoadedSampleRate{core::constants::kDefaultSampleRate};
    std::filesystem::path lastSuccessfulExportDir;
    mutable std::chrono::steady_clock::time_point lastSettingsPersistAt{};
    ChainSortMode selectedLibrarySortMode{ChainSortMode::CycleIdDescending};
    ChainSortMode selectedChainSortMode{ChainSortMode::CycleIdDescending};
    std::vector<std::string> activityNotes;
    uint64_t importWaveformLoadToken{kInitialImportWaveformLoadToken};
    std::filesystem::path importWaveformRequestedSourcePath;
    int importWaveformRequestedSampleRate{0};
    std::string lastExportFrameViewSignature;
    bool detectBoundaryEditModeEnabled{false};
    bool detectBoundarySnapToZeroCrossingEnabled{true};
    std::chrono::steady_clock::time_point lastSessionRecoverySnapshotAt{};
    bool librarySelectionSyncInProgress{false};

    struct CycleDisplayFeatures
    {
        int cycleId{kInvalidCycleId};
        std::optional<float> centroidHz;
        std::optional<float> f0Hz;
        std::optional<float> rms;
    };

    juce::String detectAdvancedHelperDefaultText{"Hover a setting to see what it does."};
    juce::String lastDetectAdvancedHelperText;

    void setupTabContents();
    void setupLists();
    void wireActions();
    void syncListRows();
    void refreshImportStatusAndRegion();
    void refreshStatusAndTabsFromModel();
    void refreshPreviewAndSettingsValues();
    void refreshTierVisibilityAndHints();
    void refreshControlEnablement();
    void refreshDiagnosticsPanel();
    void refreshListModelsIfNeeded();
    void syncLibrarySelectionFromWorkflow();
    void refreshChildControllers();
    void updateTabAvailability();
    void runAnalyzeOperation(bool reuseDetection = false);
    [[nodiscard]] bool canReextract() const;
    void runReextractOperation();
    void runSelectionOperation(WorkerOperation operation);
    [[nodiscard]] std::optional<CycleSourceSnapshot> buildCycleSourceSnapshot();
    [[nodiscard]] static std::optional<int> parseCycleId(const std::string &label);
    [[nodiscard]] std::optional<CycleDisplayFeatures> resolveCycleDisplayFeatures(int cycleId) const;
    [[nodiscard]] std::string formatCycleDisplayLabel(const CycleDisplayFeatures &features) const;
    void loadUserSettings();
    void updatePreviewRuntimeGainMute();
    [[nodiscard]] bool resolveFocusedLibraryCycleSamples(std::vector<float> &samples, int &sampleRate,
                                                         std::filesystem::path &sourcePath);
    void selectFocusedCycleFromChainRow(int selectedRow);
    void focusCycleByChainRef(const std::string &chainRef, int cycleId, FocusedCycleOrigin origin);
    void handleFocusedCycleSelection(int cycleId);
    void refreshDetectScopeFromFocus();
    void refreshLibraryScopeFromFocus();
    void refreshExportFrameViewFromChain();
    void updateFrameViewsFromAnalysis(const AnalysisCache &cache);
    [[nodiscard]] std::optional<pipeline::AnalysisWindow> currentAnalysisWindow() const;
    void saveCurrentViewport();
    void restoreCurrentViewport();
    void timerCallback() override;
    void updateDetectAdvancedHelperText();
    void applySelectedPreviewOutput(int itemId);
    void publishWorkerProgress(uint64_t runToken, std::string stage, float normalizedProgress, std::string_view message,
                               double elapsedMs = 0.0);
    [[nodiscard]] std::string workerProgressLine() const;
    void pushActivityNote(std::string message);
    void applyTabSelectionFromModel();
    static WorkflowTab tabFromIndex(int index) noexcept;
    static int tabToIndex(WorkflowTab tab) noexcept;
};
}
#endif
