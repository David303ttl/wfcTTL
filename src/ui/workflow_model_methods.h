// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_MODEL_METHODS_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_MODEL_METHODS_H

    [[nodiscard]] WorkflowTab currentTab() const noexcept;

    [[nodiscard]] RuntimeState runtimeState() const noexcept;

    [[nodiscard]] bool canEnterTab(WorkflowTab tab) const noexcept;

    [[nodiscard]] const std::vector<std::filesystem::path> &queuedSources() const noexcept;

    [[nodiscard]] const std::vector<RecentFileEntry> &recentFiles() const noexcept;

    [[nodiscard]] const std::vector<std::string> &availableCycleIds() const noexcept;

    [[nodiscard]] const PreviewDeviceInfo &preview() const noexcept;

    [[nodiscard]] const WorkflowStatus &status() const noexcept;

    [[nodiscard]] const std::optional<core::Error> &lastError() const noexcept;

    [[nodiscard]] const std::string &lastErrorDetail() const noexcept;

    [[nodiscard]] const std::optional<CrashNotice> &crashNotice() const noexcept;

    [[nodiscard]] const std::vector<std::string> &recoverableDiagnostics() const noexcept;

    [[nodiscard]] const std::filesystem::path &activeSource() const noexcept;


    [[nodiscard]] bool chainDirty() const noexcept;

    [[nodiscard]] bool hasDetectionResults() const noexcept;

    [[nodiscard]] int focusedCycleId() const noexcept;

    [[nodiscard]] const std::vector<std::string> &selectedCycleIds() const noexcept;

    [[nodiscard]] bool hasBusyDropFeedback() const noexcept;

    [[nodiscard]] const std::vector<std::string> &chainCycleIds() const noexcept;
    [[nodiscard]] int maxChainMultiplier() const noexcept;
    [[nodiscard]] int effectiveChainMultiplier() const noexcept;

    void setDetectViewport(const FrameViewViewportState &viewport) noexcept;

    void setLibraryViewport(const FrameViewViewportState &viewport) noexcept;

    void setExportViewport(const FrameViewViewportState &viewport) noexcept;

    void resetFrameViewViewports() noexcept;

    [[nodiscard]] FrameViewViewportState detectViewport() const noexcept;

    [[nodiscard]] FrameViewViewportState libraryViewport() const noexcept;

    [[nodiscard]] FrameViewViewportState exportViewport() const noexcept;

    [[nodiscard]] AnalysisRegion analysisRegion() const noexcept;

    void resetAnalysisRegion() noexcept;

    [[nodiscard]] bool setAnalysisRegion(const AnalysisRegion &region, int sourceLengthSamples) noexcept;

    [[nodiscard]] bool setAnalysisRegionEnabled(bool enabled) noexcept;

    [[nodiscard]] bool isActionEnabled(ShortcutAction action) const noexcept;

    [[nodiscard]] ShortcutAction resolveShortcut(bool ctrl, bool shift, bool textInputFocused,
                                                  int keyCode) const noexcept;

    [[nodiscard]] bool hasCycleCorrections() const noexcept;
    [[nodiscard]] bool hasCycleAnnotations() const noexcept;
    [[nodiscard]] std::vector<DetectedCycleCandidate> getCycleCorrections() const;
    [[nodiscard]] std::optional<std::pair<int, int>> effectiveCycleSpan(const std::string &cycleId) const;
    void resetCycleCorrections();

    [[nodiscard]] RuntimeSettingsSnapshot createSettingsSnapshot() const noexcept;

    [[nodiscard]] const DetectionSettings &detectionSettings() const noexcept;

    [[nodiscard]] const SelectionSettings &selectionSettings() const noexcept;

    [[nodiscard]] const ExportSettings &exportSettings() const noexcept;

    [[nodiscard]] SettingsTier getCurrentTier(ProductTab tab) const noexcept;

    void setCurrentTier(ProductTab tab, SettingsTier tier) noexcept;

    [[nodiscard]] TierState getTierState() const noexcept;

    void setTierState(const TierState &state) noexcept;

    void resetTierState() noexcept;

    [[nodiscard]] bool selectTab(WorkflowTab tab) noexcept;

    void importSources(const std::vector<std::filesystem::path> &paths);

    [[nodiscard]] bool dropSources(const std::vector<std::filesystem::path> &paths);

    void clearSource();

    [[nodiscard]] bool reloadActiveSource();

    void activateNextQueuedSource();

    void removeRecentFile(const std::filesystem::path &path);

    void markRecentFileAvailable(const std::filesystem::path &path, bool available);

    void restoreRecentFiles(const std::vector<std::filesystem::path> &paths);

    [[nodiscard]] bool beginOperation(WorkerOperation operation);

    void completeOperation(WorkerOperation operation, bool success,
                            std::optional<core::ErrorCode> error = std::nullopt,
                            std::optional<std::vector<int>> selectedCycleIds = std::nullopt,
                            std::optional<DetectionCandidateSet> analyzedCandidates = std::nullopt,
                            std::string errorDetail = {});

    void requestCancel();

    void finishCancel();

    void dismissError() noexcept;

    void setSelectionSummary(std::string summary);

    void reportSourceLoadFailure(const core::Error &error);

    [[nodiscard]] bool startPreview() noexcept;

    void stopPreview() noexcept;

    void togglePreview() noexcept;

    void setPreviewGainDb(float gainDb) noexcept;

    void setPreviewMuted(bool muted) noexcept;

    void setPreviewUnderruns(int underruns) noexcept;

    void incrementPreviewReopenAttempts() noexcept;

    [[nodiscard]] bool applyPreviewDevice(const std::string &deviceId, float deviceSampleRate);

    void previewDeviceDisconnected(std::string_view message);

    void setFocusedCycleId(int cycleId) noexcept;

    void setSelectedCycleIds(const std::vector<std::string> &cycleIds) noexcept;

    void addSelectedCycleId(const std::string &cycleId) noexcept;

    void removeSelectedCycleId(const std::string &cycleId) noexcept;

    void toggleSelectedCycleId(const std::string &cycleId) noexcept;

    void clearSelectedCycleIds() noexcept;


    [[nodiscard]] bool addCycleToChain(const std::string &chainRef);

    [[nodiscard]] bool deleteChainIndex(size_t index);
    [[nodiscard]] bool deleteChainIndices(const std::vector<size_t> &indices);

    [[nodiscard]] bool moveChainIndex(size_t fromIndex, size_t toIndex);

    [[nodiscard]] bool swapChainIndices(size_t a, size_t b);

    [[nodiscard]] bool sortChain(ChainSortMode mode,
                                  const std::unordered_map<std::string, ChainCycleSortFeatures> &cycleFeatures = {});

    [[nodiscard]] bool undo();

    [[nodiscard]] bool redo();

    void discardDirtyEdits();

    void showCrashNotice(std::string crashId, std::string timestamp, std::string causeSummary,
                          std::filesystem::path diagnosticsPath);

    void dismissCrashNotice(const std::string &crashId);

    [[nodiscard]] std::string exportReadinessMessage() const;

    [[nodiscard]] std::string underfillDiagnostics() const;

    [[nodiscard]] bool setDetectionSettings(const DetectionSettings &settings) noexcept;

    [[nodiscard]] bool setSelectionSettings(const SelectionSettings &settings) noexcept;

    [[nodiscard]] bool setExportSettings(const ExportSettings &settings) noexcept;

    [[nodiscard]] bool setPipelineSettings(const DetectionSettings &detection,
                                           const SelectionSettings &selection,
                                           const ExportSettings &exportSettings) noexcept;

    void resetSettingsToDefaults() noexcept;

    void saveCurrentFileState(double sampleRate,
                              std::optional<bool> usesPresetDuration = std::nullopt,
                              std::optional<int> presetDurationSeconds = std::nullopt);

    void restoreCurrentFileState(double sampleRate, int sourceLengthSamples);

    [[nodiscard]] const std::vector<PerFileWorkflowState> &perFileWorkflowStates() const noexcept;

    [[nodiscard]] std::optional<WorkingRegionSnapshot> currentFileWorkingRegionSnapshot() const noexcept;

    [[nodiscard]] WorkingRegionSnapshot workingRegionSnapshot(double sampleRate) const noexcept;

    void restorePerFileWorkflowStates(const std::vector<PerFileWorkflowState> &states);

    void restorePerFileWorkflowStateForSessionRecovery(const std::filesystem::path &sourcePath, const WorkingRegionSnapshot &region);

    [[nodiscard]] bool removeCycles(const std::vector<int> &indices);

    [[nodiscard]] bool editCycleBoundaries(const std::string &cycleId, int newStart, int newEnd,
                                           bool recordHistory = true);

    [[nodiscard]] std::vector<int> getCycleBoundaries(int cycleIndex) const;

    [[nodiscard]] std::string getCycleId(int cycleIndex) const;

    [[nodiscard]] CycleCuration getCycleCuration(const std::string &cycleId) const;
    void setCycleQuality(const std::vector<std::string> &cycleIds, bool isGood);
    void setCycleNotes(const std::string &cycleId, std::string notes);

#endif
