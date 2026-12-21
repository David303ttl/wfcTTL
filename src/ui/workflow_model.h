// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_MODEL_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_MODEL_H

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

#include "core/constants.h"
#include "core/error.h"
#include "ui/workflow_runtime_types.h"
#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_chain_manager.h"
#include "ui/workflow_chain_types.h"
#include "ui/workflow_history_manager.h"
#include "ui/workflow_import_manager.h"
#include "ui/workflow_navigator.h"
#include "ui/workflow_preview_manager.h"
#include "ui/workflow_settings_manager.h"
#include "ui/workflow_viewport_manager.h"
#include "ui/workflow_viewport_types.h"
#include "ui/workflow_import_types.h"
#include "ui/workflow_ports/workflow_runtime_port.h"
#include "ui/workflow_ports/workflow_import_port.h"
#include "ui/workflow_ports/workflow_detect_port.h"
#include "ui/workflow_ports/workflow_library_port.h"
#include "ui/workflow_ports/workflow_export_port.h"
#include "ui/workflow_ports/workflow_persistence_port.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowModel final : public IWorkflowRuntimePort,
                            public IWorkflowImportPort,
                            public IWorkflowDetectPort,
                            public IWorkflowLibraryPort,
                            public IWorkflowExportPort,
                            public IWorkflowPersistencePort
{
  public:
    WorkflowModel();
    #include "ui/workflow_model_methods.h"

  private:

    [[nodiscard]] bool performChainEdit(std::function<bool()> editAction);

    [[nodiscard]] WorkingRegionSnapshot liveRegionSnapshot(double sampleRate) const noexcept;

    template <typename Mutator>
    [[nodiscard]] bool applyChangeAndRefresh(Mutator&& mutator)
    {
        if (!std::forward<Mutator>(mutator)())
        {
            return false;
        }
        rebuildStatus();
        return true;
    }

    void refreshStatus() noexcept
    {
        rebuildStatus();
    }

    template <typename UpdateFunc>
    [[nodiscard]] bool updateSettings(UpdateFunc updateFunc);

    template <typename UpdateFunc, typename PostUpdateFunc>
    [[nodiscard]] bool updateSettings(UpdateFunc updateFunc, PostUpdateFunc postUpdateFunc);

    struct Snapshot
    {
        std::filesystem::path activeSource;
        std::vector<std::filesystem::path> queuedSources;
        std::vector<std::string> availableCycleIds;
        std::vector<std::string> selectedCycleIds;
        std::vector<std::string> chainCycleIds;
        RuntimeSettingsSnapshot runtimeSettings{};
        bool hasDetectionResults{false};
        bool chainDirty{false};
        int focusedCycleId{0};
        FrameViewViewportState detectViewport{};
        FrameViewViewportState libraryViewport{};
        FrameViewViewportState exportViewport{};
        AnalysisRegion analysisRegion{};
        CycleSpanMap detectedCycleSpans;
        CycleSpanMap correctedCycleSpans;
        CycleCurationMap cycleCurations;
        int analyzedSourceLengthSamples{0};
        int sourceLengthSamples{0};
        TierState tierState{};
    };

    void stopPreviewForWorker();
    void clearErrorState() noexcept;
    void setErrorState(core::ErrorCode code, std::string detail = {});
    void clearAnalysisResults(bool clearHistory) noexcept;
    void resetSourceDerivedState(bool clearHistory) noexcept;
    void rebuildStatus();
    void captureCommittedSnapshot();
    void restoreCommittedSnapshot();
    [[nodiscard]] WorkflowHistoryState makeHistoryState() const;
    void restoreHistoryState(const WorkflowHistoryState &state);
    [[nodiscard]] bool canExportFromChain() const noexcept;
    [[nodiscard]] int availableUniqueCycleCount() const noexcept;
    [[nodiscard]] WorkflowNavigator::TabEligibility tabEligibility() const noexcept;
    [[nodiscard]] bool selectTabInternal(WorkflowTab tab) noexcept;
    void addRecoverableDiagnostic(std::string message);

    [[nodiscard]] PerFileWorkflowState *findPerFileStateEntry(const std::filesystem::path &sourcePath) noexcept;

    void upsertPerFileStateEntry(const std::filesystem::path &sourcePath, const WorkingRegionSnapshot &region);

    WorkflowTab currentTab_{WorkflowTab::Import};
    WorkflowNavigator navigator_{};
    WorkflowSettingsManager settingsManager_{};
    WorkflowHistoryManager historyManager_{};
    RuntimeState runtimeState_{RuntimeState::Idle};
    WorkerOperation currentOperation_{WorkerOperation::Analyze};
    WorkflowImportManager importManager_{};
    WorkflowPreviewManager previewManager_{};
    std::vector<std::string> availableCycleIds_;
    std::vector<std::string> selectedCycleIds_;
    WorkflowChainManager chainManager_{};
    Snapshot committedSnapshot_;
    WorkflowStatus status_;
    std::optional<core::Error> lastError_;
    std::string lastErrorDetail_;
    std::string sourceLoadFailure_;
    std::string selectionSummary_;
    WorkflowViewportManager viewportManager_{};
    WorkflowAuxStateManager auxStateManager_{};
    CycleSpanMap detectedCycleSpans_{};
    CycleSpanMap correctedCycleSpans_{};
    CycleCurationMap cycleCurations_{};
    int analyzedSourceLengthSamples_{0};
    int focusedCycleId_{0};
    int detectionCycleCount_{0};
    bool hasDetectionResults_{false};
    bool chainDirty_{false};
    int sourceLengthSamples_{0};
    double loadedSourceSampleRate_{0.0};
    std::vector<std::string> recoverableUxDiagnostics_;

    std::vector<PerFileWorkflowState> perFileWorkflowStates_;
};

[[nodiscard]] std::string_view toString(RuntimeState state) noexcept;

}

#endif
