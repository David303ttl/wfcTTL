// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_model.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <sstream>
#include <unordered_set>

#include "core/constants.h"
#include "pipeline/settings.h"

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr int kNoFeasibleMultiplier = 0;
constexpr float kMinSampleRateHz = 0.0f;
constexpr float kDisplaySampleRateKhz = 0.001f;
constexpr char kStatusAudioPending[] = "pending";
constexpr char kStatusPreviewActive[] = "Preview active";
constexpr char kImportPrompt[] = "Load, drop, or queue a source file.";
constexpr char kImportReadyPrompt[] = "Active source ready. Queue entries stay pending until activated.";
constexpr char kImportBusyPrompt[] = "Import busy. Drop rejected while a worker job is active.";
constexpr char kDetectReadyPrompt[] =
    "Preview results or pick cycles for a chain.";
constexpr char kDetectAnalyzePrompt[] =
    "Analyze the active source to commit detection and initial selection.";
constexpr char kDetectBlockedPrompt[] = "Analyze is blocked until a valid source is loaded.";
constexpr char kLibraryEmptyPrompt[] = "Cycle library is empty until analysis commits.";
constexpr char kLibraryReadyPrompt[] =
    "Edit chain content manually. Duplicates are allowed in a single chain.";
constexpr size_t kRecoverableDiagnosticsLimit = 12;

[[nodiscard]] bool isWorkerActive(const RuntimeState state) noexcept
{
    return state == RuntimeState::Running || state == RuntimeState::Canceling;
}

}

WorkflowModel::WorkflowModel()
{
    auto selectionSettings = settingsManager_.selectionSettings();
    selectionSettings.targetCount = core::constants::kUiDefaultTargetFrameCount;
    static_cast<void>(settingsManager_.setSelectionSettings(selectionSettings));

    auto exportSettings = settingsManager_.exportSettings();
    auto defaultExport = ExportSettings::defaults();
    defaultExport.setSampleRate(exportSettings.sampleRate);
    exportSettings.frameLength = defaultExport.frameLength;
    static_cast<void>(settingsManager_.setExportSettings(exportSettings));

    captureCommittedSnapshot();
    rebuildStatus();
}

WorkflowTab WorkflowModel::currentTab() const noexcept { return currentTab_; }

RuntimeState WorkflowModel::runtimeState() const noexcept { return runtimeState_; }

const std::vector<std::filesystem::path> &WorkflowModel::queuedSources() const noexcept
{
    return importManager_.queuedSources();
}

const std::vector<RecentFileEntry> &WorkflowModel::recentFiles() const noexcept
{
    return importManager_.recentFiles();
}

const std::vector<std::string> &WorkflowModel::availableCycleIds() const noexcept
{
    return availableCycleIds_;
}

const PreviewDeviceInfo &WorkflowModel::preview() const noexcept { return previewManager_.preview(); }

const WorkflowStatus &WorkflowModel::status() const noexcept { return status_; }

const std::optional<core::Error> &WorkflowModel::lastError() const noexcept { return lastError_; }

const std::string &WorkflowModel::lastErrorDetail() const noexcept { return lastErrorDetail_; }

void WorkflowModel::clearErrorState() noexcept
{
    lastError_.reset();
    lastErrorDetail_.clear();
}

void WorkflowModel::setErrorState(const core::ErrorCode code, std::string detail)
{
    lastError_ = core::makeError(code);
    lastErrorDetail_ = std::move(detail);
}

const std::optional<CrashNotice> &WorkflowModel::crashNotice() const noexcept
{
    return auxStateManager_.crashNotice();
}

const std::vector<std::string> &WorkflowModel::recoverableDiagnostics() const noexcept
{
    return recoverableUxDiagnostics_;
}

const std::filesystem::path &WorkflowModel::activeSource() const noexcept { return importManager_.activeSource(); }


bool WorkflowModel::chainDirty() const noexcept { return chainDirty_; }

bool WorkflowModel::hasDetectionResults() const noexcept { return hasDetectionResults_; }

int WorkflowModel::focusedCycleId() const noexcept { return focusedCycleId_; }

const std::vector<std::string> &WorkflowModel::selectedCycleIds() const noexcept
{
    return selectedCycleIds_;
}

bool WorkflowModel::hasBusyDropFeedback() const noexcept { return importManager_.hasBusyDropFeedback(); }

const std::vector<std::string> &WorkflowModel::chainCycleIds() const noexcept
{
    return chainManager_.chainCycleIds();
}

bool WorkflowModel::canEnterTab(const WorkflowTab tab) const noexcept
{
    return navigator_.canEnterTab(tab, tabEligibility());
}

void WorkflowModel::setDetectViewport(const FrameViewViewportState &viewport) noexcept
{
    viewportManager_.setDetectViewport(viewport);
}

void WorkflowModel::setLibraryViewport(const FrameViewViewportState &viewport) noexcept
{
    viewportManager_.setLibraryViewport(viewport);
}

void WorkflowModel::setExportViewport(const FrameViewViewportState &viewport) noexcept
{
    viewportManager_.setExportViewport(viewport);
}

void WorkflowModel::resetFrameViewViewports() noexcept
{
    viewportManager_.resetFrameViewViewports();
}

FrameViewViewportState WorkflowModel::detectViewport() const noexcept
{
    return viewportManager_.detectViewport();
}

FrameViewViewportState WorkflowModel::libraryViewport() const noexcept
{
    return viewportManager_.libraryViewport();
}

FrameViewViewportState WorkflowModel::exportViewport() const noexcept
{
    return viewportManager_.exportViewport();
}

AnalysisRegion WorkflowModel::analysisRegion() const noexcept
{
    return auxStateManager_.analysisRegion();
}

void WorkflowModel::resetAnalysisRegion() noexcept
{
    auxStateManager_.resetAnalysisRegion();
}

bool WorkflowModel::setAnalysisRegion(const AnalysisRegion &region, const int sourceLengthSamples) noexcept
{
    sourceLengthSamples_ = std::max(core::constants::kNoCycleId, sourceLengthSamples);
    return auxStateManager_.setAnalysisRegion(region, sourceLengthSamples);
}

bool WorkflowModel::setAnalysisRegionEnabled(const bool enabled) noexcept
{
    return auxStateManager_.setAnalysisRegionEnabled(enabled);
}

bool WorkflowModel::isActionEnabled(const ShortcutAction action) const noexcept
{
    return auxStateManager_.isActionEnabled(action, runtimeState_ == RuntimeState::Idle,
                                            runtimeState_ == RuntimeState::Running,
                                            !importManager_.activeSource().empty(),
                                            previewManager_.preview().active, focusedCycleId_,
                                            canExportFromChain(), !availableCycleIds_.empty(),
                                            historyManager_.canUndo(), historyManager_.canRedo());
}

ShortcutAction WorkflowModel::resolveShortcut(const bool ctrl, const bool shift,
                                              const bool textInputFocused, const int keyCode) const noexcept
{
    return auxStateManager_.resolveShortcut(ctrl, shift, textInputFocused, keyCode);
}

bool WorkflowModel::hasCycleAnnotations() const noexcept
{
    return !cycleCurations_.empty();
}

bool WorkflowModel::hasCycleCorrections() const noexcept
{
    return !correctedCycleSpans_.empty();
}

std::vector<DetectedCycleCandidate> WorkflowModel::getCycleCorrections() const
{
    std::vector<DetectedCycleCandidate> candidates;
    candidates.reserve(availableCycleIds_.size());
    for (const auto &cycleId : availableCycleIds_)
    {
        const auto span = effectiveCycleSpan(cycleId);
        if (span.has_value())
        {
            candidates.push_back({cycleId, span->first, span->second});
        }
    }
    return candidates;
}

std::optional<std::pair<int, int>> WorkflowModel::effectiveCycleSpan(const std::string &cycleId) const
{
    if (const auto corrected = correctedCycleSpans_.find(cycleId); corrected != correctedCycleSpans_.end())
    {
        return corrected->second;
    }
    if (const auto detected = detectedCycleSpans_.find(cycleId); detected != detectedCycleSpans_.end())
    {
        return detected->second;
    }
    return std::nullopt;
}

void WorkflowModel::resetCycleCorrections()
{
    if (runtimeState_ != RuntimeState::Idle || correctedCycleSpans_.empty())
    {
        return;
    }
    const auto previous = makeHistoryState();
    correctedCycleSpans_.clear();
    historyManager_.push(previous);
    chainDirty_ = true;
    rebuildStatus();
}

RuntimeSettingsSnapshot WorkflowModel::createSettingsSnapshot() const noexcept
{
    return settingsManager_.snapshot();
}

const DetectionSettings &WorkflowModel::detectionSettings() const noexcept
{
    return settingsManager_.detectionSettings();
}

const SelectionSettings &WorkflowModel::selectionSettings() const noexcept
{
    return settingsManager_.selectionSettings();
}

const ExportSettings &WorkflowModel::exportSettings() const noexcept
{
    return settingsManager_.exportSettings();
}

SettingsTier WorkflowModel::getCurrentTier(const ProductTab tab) const noexcept
{
    return settingsManager_.currentTier(tab);
}

void WorkflowModel::setCurrentTier(const ProductTab tab, const SettingsTier tier) noexcept
{
    settingsManager_.setCurrentTier(tab, tier);
}

TierState WorkflowModel::getTierState() const noexcept
{
    return settingsManager_.tierState();
}

void WorkflowModel::setTierState(const TierState &state) noexcept
{
    settingsManager_.setTierState(state);
}

void WorkflowModel::resetTierState() noexcept
{
    settingsManager_.resetTierState();
}

bool WorkflowModel::selectTab(const WorkflowTab tab) noexcept
{
    if (!selectTabInternal(tab))
    {
        return false;
    }
    refreshStatus();
    return true;
}

void WorkflowModel::importSources(const std::vector<std::filesystem::path> &paths)
{
    if (loadedSourceSampleRate_ > 0.0)
    {
        saveCurrentFileState(loadedSourceSampleRate_);
    }

    const auto result = importManager_.importSources(paths, isWorkerActive(runtimeState_));
    if (result == ImportSourcesResult::BusyRejected)
    {
        addRecoverableDiagnostic("Import drop rejected while worker is active.");
        rebuildStatus();
        return;
    }
    if (result == ImportSourcesResult::UnsupportedFormat)
    {
        setErrorState(core::ErrorCode::UnsupportedFormat);
        runtimeState_ = RuntimeState::Idle;
        addRecoverableDiagnostic("Unsupported file extension was rejected during import.");
        rebuildStatus();
        return;
    }

    resetSourceDerivedState(true);
    clearErrorState();
    runtimeState_ = RuntimeState::Idle;
    if (currentTab_ == WorkflowTab::ChainExport)
    {
        currentTab_ = WorkflowTab::Import;
    }

    rebuildStatus();
}

bool WorkflowModel::dropSources(const std::vector<std::filesystem::path> &paths)
{
    importSources(paths);
    return !importManager_.hasBusyDropFeedback() && !lastError_.has_value();
}

bool WorkflowModel::reloadActiveSource()
{
    if (runtimeState_ != RuntimeState::Idle || importManager_.activeSource().empty())
    {
        return false;
    }

    stopPreview();
    if (loadedSourceSampleRate_ > 0.0)
    {
        saveCurrentFileState(loadedSourceSampleRate_);
    }
    resetSourceDerivedState(true);
    clearErrorState();
    currentTab_ = WorkflowTab::Import;
    captureCommittedSnapshot();
    rebuildStatus();
    return true;
}

void WorkflowModel::clearSource()
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return;
    }

    stopPreview();
    importManager_.clearSourceState();
    resetSourceDerivedState(true);
    clearErrorState();
    runtimeState_ = RuntimeState::Idle;
    currentTab_ = WorkflowTab::Import;
    captureCommittedSnapshot();
    rebuildStatus();
}

void WorkflowModel::activateNextQueuedSource()
{
    if (loadedSourceSampleRate_ > 0.0)
    {
        saveCurrentFileState(loadedSourceSampleRate_);
    }

    const auto activateResult = importManager_.activateNextQueuedSource(runtimeState_ == RuntimeState::Idle);
    if (activateResult == ActivateQueuedSourceResult::NoChange)
    {
        return;
    }

    if (activateResult == ActivateQueuedSourceResult::Activated)
    {
        resetSourceDerivedState(false);
        currentTab_ = WorkflowTab::Import;
    }
    rebuildStatus();
}

void WorkflowModel::removeRecentFile(const std::filesystem::path &path)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        importManager_.removeRecentFile(path);
        return true;
    }));
}

void WorkflowModel::markRecentFileAvailable(const std::filesystem::path &path, const bool available)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        importManager_.markRecentFileAvailable(path, available);
        const auto it = std::find_if(
            perFileWorkflowStates_.begin(),
            perFileWorkflowStates_.end(),
            [&path](const PerFileWorkflowState &entry)
            {
                return entry.sourcePath == path;
            });
        if (it != perFileWorkflowStates_.end())
        {
            it->available = available;
        }
        return true;
    }));
}

void WorkflowModel::restoreRecentFiles(const std::vector<std::filesystem::path> &paths)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        importManager_.restoreRecentFiles(paths, isWorkerActive(runtimeState_));
        return true;
    }));
}

bool WorkflowModel::beginOperation(const WorkerOperation operation)
{
    
    if (runtimeState_ != RuntimeState::Idle)
    {
        return false;
    }

    if (operation == WorkerOperation::Export && !canExportFromChain())
    {
        setErrorState(core::ErrorCode::UnderfilledSelectionExportBlocked);
        runtimeState_ = RuntimeState::Idle;
        rebuildStatus();
        return false;
    }
    
    const auto settingsValidation = settingsManager_.validate();
    if (!settingsValidation.isValid || !settingsValidation.canRun)
    {
        setErrorState(core::ErrorCode::InternalRuntimeError);
        runtimeState_ = RuntimeState::Idle;
        addRecoverableDiagnostic("Runtime settings validation failed: " + settingsValidation.summary());
        rebuildStatus();
        return false;
    }

    stopPreviewForWorker();
    currentOperation_ = operation;
    runtimeState_ = RuntimeState::Running;
    clearErrorState();
    importManager_.clearBusyDropFeedback();
    captureCommittedSnapshot();
    rebuildStatus();
    return true;
}

void WorkflowModel::completeOperation(const WorkerOperation operation, const bool success,
                                      const std::optional<core::ErrorCode> error,
                                      const std::optional<std::vector<int>> selectedCycleIds,
                                      const std::optional<DetectionCandidateSet> analyzedCandidates,
                                      std::string errorDetail)
{
    const auto resetChainEditState = [this]() {
        chainDirty_ = false;
        historyManager_.clear();
    };

    if (operation != currentOperation_)
    {
        return;
    }
    if (runtimeState_ == RuntimeState::Canceling)
    {
        if (operation != WorkerOperation::Export || !success)
        {
            finishCancel();
            return;
        }
    }
    else if (runtimeState_ != RuntimeState::Running)
    {
        return;
    }
    if (!success)
    {
        if (operation == WorkerOperation::Analyze)
        {
            clearAnalysisResults(true);
        }
        const auto effectiveError = error.value_or(core::ErrorCode::InternalRuntimeError);
        runtimeState_ = RuntimeState::Idle;
        if (effectiveError == core::ErrorCode::UnderfilledSelectionExportBlocked && selectedCycleIds &&
            (operation == WorkerOperation::AutoPick || operation == WorkerOperation::Repick))
        {
            historyManager_.push(makeHistoryState());
            chainManager_.setChainFromCycleIds(*selectedCycleIds);
            selectionSummary_.clear();
            chainDirty_ = true;
        }
        setErrorState(effectiveError, std::move(errorDetail));
        std::string diagnostic = "Operation failed: ";
        diagnostic += std::string(core::toString(effectiveError));
        diagnostic += " | ";
        diagnostic += !lastErrorDetail_.empty() ? lastErrorDetail_ : lastError_->message;
        addRecoverableDiagnostic(std::move(diagnostic));
        rebuildStatus();
        return;
    }

    const auto previousWorkflowState = makeHistoryState();
    const auto updateFocusedCycleFromChain = [this]() {
        const auto &chainIds = chainManager_.chainCycleIds();
        focusedCycleId_ = chainIds.empty()
                              ? core::constants::kNoCycleId
                              : WorkflowChainManager::parseCycleIdFromLabel(chainIds.front())
                                    .value_or(core::constants::kNoCycleId);
    };

    switch (operation)
    {
    case WorkerOperation::Analyze:
    {
        if (!analyzedCandidates.has_value() || analyzedCandidates->sourceLengthSamples <= 0 ||
            analyzedCandidates->candidates.empty())
        {
            runtimeState_ = RuntimeState::Idle;
            setErrorState(core::ErrorCode::InternalRuntimeError,
                          "Analyze did not return detected candidate spans and source length.");
            rebuildStatus();
            return;
        }
        std::unordered_set<std::string> candidateIds;
        for (const auto &candidate : analyzedCandidates->candidates)
        {
            if (candidate.cycleId.empty() || candidate.startSample < 0 ||
                candidate.endSample <= candidate.startSample ||
                candidate.endSample > analyzedCandidates->sourceLengthSamples ||
                !candidateIds.insert(candidate.cycleId).second)
            {
                runtimeState_ = RuntimeState::Idle;
                setErrorState(core::ErrorCode::InvalidAudio, "Analyze returned invalid or duplicate cycle spans.");
                rebuildStatus();
                return;
            }
        }
        hasDetectionResults_ = true;
        analyzedSourceLengthSamples_ = analyzedCandidates->sourceLengthSamples;
        detectionCycleCount_ = static_cast<int>(analyzedCandidates->candidates.size());
        correctedCycleSpans_.clear();
        detectedCycleSpans_.clear();
        cycleCurations_.clear();
        selectionSummary_.clear();
        availableCycleIds_.clear();
        for (const auto &candidate : analyzedCandidates->candidates)
        {
            availableCycleIds_.push_back(candidate.cycleId);
            detectedCycleSpans_.emplace(candidate.cycleId,
                                        std::pair{candidate.startSample, candidate.endSample});
        }
        selectedCycleIds_.clear();
        chainManager_.clear();
        focusedCycleId_ = availableCycleIds_.empty()
                              ? core::constants::kNoCycleId
                              : WorkflowChainManager::parseCycleIdFromLabel(availableCycleIds_.front())
                                    .value_or(core::constants::kNoCycleId);
        static_cast<void>(selectTabInternal(WorkflowTab::DetectAnalyze));
        resetChainEditState();
        break;
    }
    case WorkerOperation::Reextract:
    {
        hasDetectionResults_ = true;
        selectionSummary_.clear();
        break;
    }
    case WorkerOperation::AutoPick:
    case WorkerOperation::Repick:
    {
        if (!selectedCycleIds || selectedCycleIds->empty())
        {
            runtimeState_ = RuntimeState::Idle;
            setErrorState(core::ErrorCode::UnderfilledSelectionExportBlocked);
            rebuildStatus();
            return;
        }
        chainManager_.setChainFromCycleIds(*selectedCycleIds);
        if (chainManager_.chainCycleIds() != previousWorkflowState.chainCycleIds)
        {
            historyManager_.push(previousWorkflowState);
        }
        chainDirty_ = false;
        updateFocusedCycleFromChain();
        static_cast<void>(selectTabInternal(WorkflowTab::ChainExport));
        break;
    }
    case WorkerOperation::GenerateChainSet:
    {
        const auto targetCount = settingsManager_.selectionSettings().targetCount;
        auto multiplier = effectiveChainMultiplier();
        if (selectedCycleIds.has_value())
        {
            const auto unbounded = settingsManager_.selectionSettings().unbounded;
            if (unbounded && targetCount > core::constants::kNoCycleId)
            {
                multiplier = std::clamp(static_cast<int>(selectedCycleIds->size()) / targetCount,
                                        core::constants::kSelectionChainMultiplierMin,
                                        core::constants::kSelectionChainMultiplierMax);
            }
            const auto requestedTotal = targetCount * multiplier;
            if (static_cast<int>(selectedCycleIds->size()) < requestedTotal)
            {
                runtimeState_ = RuntimeState::Idle;
                setErrorState(core::ErrorCode::UnderfilledSelectionExportBlocked);
                rebuildStatus();
                return;
            }
            chainManager_.setChainFromCycleIds(*selectedCycleIds, requestedTotal);
        }
        else if (availableUniqueCycleCount() < targetCount * multiplier)
        {
            runtimeState_ = RuntimeState::Idle;
            setErrorState(core::ErrorCode::UnderfilledSelectionExportBlocked);
            rebuildStatus();
            return;
        }
        if (chainManager_.chainCycleIds() != previousWorkflowState.chainCycleIds)
        {
            historyManager_.push(previousWorkflowState);
        }
        chainDirty_ = false;
        updateFocusedCycleFromChain();
        static_cast<void>(selectTabInternal(WorkflowTab::ChainExport));
        break;
    }
    case WorkerOperation::Export:
        chainDirty_ = false;
        static_cast<void>(selectTabInternal(WorkflowTab::ChainExport));
        break;
    case WorkerOperation::SaveCycles:
        static_cast<void>(selectTabInternal(WorkflowTab::CycleLibrary));
        break;
    }

    runtimeState_ = RuntimeState::Idle;
    clearErrorState();
    captureCommittedSnapshot();
    rebuildStatus();
}

void WorkflowModel::requestCancel()
{
    if (runtimeState_ != RuntimeState::Running)
    {
        return;
    }

    static_cast<void>(applyChangeAndRefresh([&]() {
        runtimeState_ = RuntimeState::Canceling;
        return true;
    }));
}

void WorkflowModel::finishCancel()
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        restoreCommittedSnapshot();
        runtimeState_ = RuntimeState::Idle;
        clearErrorState();
        return true;
    }));
}

void WorkflowModel::dismissError() noexcept
{
    if (!lastError_.has_value())
    {
        return;
    }

    static_cast<void>(applyChangeAndRefresh([&]() {
        clearErrorState();
        importManager_.clearBusyDropFeedback();
        return true;
    }));
}

void WorkflowModel::setSelectionSummary(std::string summary)
{
    selectionSummary_ = std::move(summary);
    rebuildStatus();
}

void WorkflowModel::reportSourceLoadFailure(const core::Error &error)
{
    sourceLoadFailure_ = "Could not load the active source. " + std::string(error.message);
    addRecoverableDiagnostic(sourceLoadFailure_);
    rebuildStatus();
}

bool WorkflowModel::startPreview() noexcept
{
    if (!previewManager_.startPreview(runtimeState_ == RuntimeState::Idle, focusedCycleId_))
    {
        return false;
    }
    refreshStatus();
    return true;
}

void WorkflowModel::stopPreview() noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        previewManager_.stopPreview();
        return true;
    }));
}

void WorkflowModel::togglePreview() noexcept
{
    if (previewManager_.togglePreview(runtimeState_ == RuntimeState::Idle, focusedCycleId_))
    {
        refreshStatus();
    }
}

void WorkflowModel::setPreviewGainDb(float gainDb) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        previewManager_.setPreviewGainDb(gainDb);
        return true;
    }));
}

void WorkflowModel::setPreviewMuted(const bool muted) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        previewManager_.setPreviewMuted(muted);
        return true;
    }));
}

void WorkflowModel::setPreviewUnderruns(const int underruns) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() { return previewManager_.setPreviewUnderruns(underruns); }));
}

void WorkflowModel::incrementPreviewReopenAttempts() noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        previewManager_.incrementPreviewReopenAttempts();
        return true;
    }));
}

bool WorkflowModel::applyPreviewDevice(const std::string &deviceId, const float deviceSampleRate)
{
    if (!previewManager_.applyPreviewDevice(runtimeState_ == RuntimeState::Idle, deviceId, deviceSampleRate))
    {
        return false;
    }
    refreshStatus();
    return true;
}

void WorkflowModel::previewDeviceDisconnected(const std::string_view message)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        previewManager_.previewDeviceDisconnected(message);
        addRecoverableDiagnostic("Preview device disconnected; playback stopped cleanly.");
        return true;
    }));
}

void WorkflowModel::setFocusedCycleId(const int cycleId) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        if (focusedCycleId_ == cycleId)
        {
            return false;
        }
        focusedCycleId_ = cycleId;
        return true;
    }));
}

void WorkflowModel::setSelectedCycleIds(const std::vector<std::string> &cycleIds) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        if (selectedCycleIds_ == cycleIds)
        {
            return false;
        }
        selectedCycleIds_ = cycleIds;
        return true;
    }));
}

void WorkflowModel::addSelectedCycleId(const std::string &cycleId) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        const auto it = std::find(selectedCycleIds_.begin(), selectedCycleIds_.end(), cycleId);
        if (it == selectedCycleIds_.end())
        {
            selectedCycleIds_.push_back(cycleId);
            return true;
        }
        return false;
    }));
}

void WorkflowModel::removeSelectedCycleId(const std::string &cycleId) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        const auto it = std::find(selectedCycleIds_.begin(), selectedCycleIds_.end(), cycleId);
        if (it == selectedCycleIds_.end())
        {
            return false;
        }
        selectedCycleIds_.erase(it);
        return true;
    }));
}

void WorkflowModel::toggleSelectedCycleId(const std::string &cycleId) noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        const auto it = std::find(selectedCycleIds_.begin(), selectedCycleIds_.end(), cycleId);
        if (it != selectedCycleIds_.end())
        {
            selectedCycleIds_.erase(it);
        }
        else
        {
            selectedCycleIds_.push_back(cycleId);
        }
        return true;
    }));
}

void WorkflowModel::clearSelectedCycleIds() noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        if (selectedCycleIds_.empty())
        {
            return false;
        }
        selectedCycleIds_.clear();
        return true;
    }));
}

bool WorkflowModel::addCycleToChain(const std::string &chainRef)
{
    return performChainEdit([this, &chainRef]() {
        const auto cycleId = WorkflowChainManager::chainRefCycleId(chainRef);
        if (!cycleId.has_value() || !chainManager_.addCycleToChain(chainRef))
        {
            return false;
        }
        focusedCycleId_ = *cycleId;
        return true;
    });
}

bool WorkflowModel::deleteChainIndex(const size_t index)
{
    return performChainEdit([this, index]() {
        if (!chainManager_.canDeleteChainIndex(index))
        {
            return false;
        }
        static_cast<void>(chainManager_.deleteChainIndex(index));
        return true;
    });
}

bool WorkflowModel::deleteChainIndices(const std::vector<size_t> &indices)
{
    return performChainEdit([this, &indices]() {
        auto ordered = indices;
        std::sort(ordered.begin(), ordered.end());
        ordered.erase(std::unique(ordered.begin(), ordered.end()), ordered.end());
        if (ordered.empty() || !chainManager_.canDeleteChainIndex(ordered.back()))
        {
            return false;
        }
        for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
        {
            static_cast<void>(chainManager_.deleteChainIndex(*it));
        }
        return true;
    });
}

bool WorkflowModel::moveChainIndex(const size_t fromIndex, const size_t toIndex)
{
    return performChainEdit([this, fromIndex, toIndex]() {
        if (!chainManager_.canMoveChainIndex(fromIndex, toIndex))
        {
            return false;
        }
        static_cast<void>(chainManager_.moveChainIndex(fromIndex, toIndex));
        return true;
    });
}

bool WorkflowModel::swapChainIndices(const size_t a, const size_t b)
{
    return performChainEdit([this, a, b]() {
        if (!chainManager_.canSwapChainIndices(a, b))
        {
            return false;
        }
        static_cast<void>(chainManager_.swapChainIndices(a, b));
        return true;
    });
}

bool WorkflowModel::sortChain(const ChainSortMode mode,
                              const std::unordered_map<std::string, ChainCycleSortFeatures> &cycleFeatures)
{
    return performChainEdit([this, mode, &cycleFeatures]() {
        return chainManager_.sortChain(mode, cycleFeatures);
    });
}

bool WorkflowModel::undo()
{
    if (!isActionEnabled(ShortcutAction::Undo))
    {
        return false;
    }

    WorkflowHistoryState restoredState;
    if (!historyManager_.undo(makeHistoryState(), restoredState))
    {
        return false;
    }
    return applyChangeAndRefresh([&]() {
        restoreHistoryState(restoredState);
        return true;
    });
}

bool WorkflowModel::redo()
{
    if (!isActionEnabled(ShortcutAction::Redo))
    {
        return false;
    }

    WorkflowHistoryState restoredState;
    if (!historyManager_.redo(makeHistoryState(), restoredState))
    {
        return false;
    }
    return applyChangeAndRefresh([&]() {
        restoreHistoryState(restoredState);
        return true;
    });
}

void WorkflowModel::discardDirtyEdits()
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return;
    }

    static_cast<void>(applyChangeAndRefresh([&]() {
        restoreCommittedSnapshot();
        historyManager_.clear();
        return true;
    }));
}

void WorkflowModel::showCrashNotice(std::string crashId, std::string timestamp, std::string causeSummary,
                                    std::filesystem::path diagnosticsPath)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        return auxStateManager_.showCrashNotice(std::move(crashId), std::move(timestamp), std::move(causeSummary),
                                                std::move(diagnosticsPath));
    }));
}

void WorkflowModel::dismissCrashNotice(const std::string &crashId)
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        if (!auxStateManager_.dismissCrashNotice(crashId))
        {
            return false;
        }
        addRecoverableDiagnostic("Crash notice dismissed by user.");
        return true;
    }));
}

std::string WorkflowModel::exportReadinessMessage() const
{
    const auto targetCount = settingsManager_.selectionSettings().targetCount;
    const auto currentCount = static_cast<int>(chainManager_.chainCycleIds().size());
    if (chainManager_.chainCycleIds().empty())
    {
        std::ostringstream stream;
        stream << "Add cycles before export (target: " << targetCount << ").";
        return stream.str();
    }
    if (!core::constants::isSupportedExportFrameCount(targetCount))
    {
        std::ostringstream stream;
        stream << "Target count " << targetCount
               << " is unsupported. Export supports target counts "
               << core::constants::kSupportedExportFrameCountsText
               << ".";
        return stream.str();
    }
    if (currentCount < targetCount)
    {
        std::ostringstream stream;
        stream << "Chain has " << currentCount << '/' << targetCount << " cycles. Add "
               << (targetCount - currentCount) << " more.";
        return stream.str();
    }
    const auto chainCount = effectiveChainMultiplier();
    const auto planned = chainCount * targetCount;
    if (chainCount == 1 && currentCount == planned)
    {
        std::ostringstream stream;
        stream << "Export ready (1 chain x " << targetCount << " cycles).";
        return stream.str();
    }
    std::ostringstream stream;
    stream << "Export ready: " << chainCount << (chainCount == 1 ? " chain" : " chains") << " x " << targetCount
           << " cycles = " << planned << " cycles";
    if (currentCount > planned)
    {
        stream << " (" << planned << " of " << currentCount << " export chain cycles used, "
               << (currentCount - planned) << " ignored)";
    }
    else if (currentCount < planned)
    {
        stream << " (" << (planned - currentCount) << " cycles filled from available cycles)";
    }
    stream << ".";
    return stream.str();
}

std::string WorkflowModel::underfillDiagnostics() const
{
    std::ostringstream stream;
    const auto targetCount = settingsManager_.selectionSettings().targetCount;
    const auto multiplier = effectiveChainMultiplier();
    const auto requestedTotal = targetCount * multiplier;
    const auto availableUnique = availableUniqueCycleCount();
    const auto feasibleMultiplier =
        targetCount > core::constants::kNoCycleId ? availableUnique / targetCount : kNoFeasibleMultiplier;
    stream << "Requested total: " << requestedTotal << " cycles (" << multiplier << " chains x " << targetCount
           << ") | Available unique cycles: " << availableUnique
           << " | Max feasible chains: " << std::max(feasibleMultiplier, kNoFeasibleMultiplier);
    return stream.str();
}

bool WorkflowModel::setDetectionSettings(const DetectionSettings &settings) noexcept
{
    return updateSettings([&settings](WorkflowSettingsManager &mgr) { return mgr.setDetectionSettings(settings); });
}

bool WorkflowModel::setSelectionSettings(const SelectionSettings &settings) noexcept
{
    const auto previousTargetCount = settingsManager_.selectionSettings().targetCount;
    return updateSettings([&settings](WorkflowSettingsManager &mgr) { return mgr.setSelectionSettings(settings); },
                          [this, &settings, previousTargetCount]() {
                              if (settings.targetCount != previousTargetCount &&
                                  !chainManager_.chainCycleIds().empty())
                              {
                                  chainDirty_ = true;
                              }
                          });
}

bool WorkflowModel::setExportSettings(const ExportSettings &settings) noexcept
{
    return updateSettings([&settings](WorkflowSettingsManager &mgr) { return mgr.setExportSettings(settings); });
}

bool WorkflowModel::setPipelineSettings(const DetectionSettings &detection, const SelectionSettings &selection,
                                        const ExportSettings &exportSettings) noexcept
{
    const auto previousTargetCount = settingsManager_.selectionSettings().targetCount;
    return updateSettings(
        [&detection, &selection, &exportSettings](WorkflowSettingsManager &manager) {
            return manager.setPipelineSettings(detection, selection, exportSettings);
        },
        [this, &selection, previousTargetCount]() {
            if (selection.targetCount != previousTargetCount && !chainManager_.chainCycleIds().empty())
            {
                chainDirty_ = true;
            }
        });
}

void WorkflowModel::resetSettingsToDefaults() noexcept
{
    static_cast<void>(applyChangeAndRefresh([&]() {
        settingsManager_.resetToDefaults();
        return true;
    }));
}

bool WorkflowModel::removeCycles(const std::vector<int> &indices)
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return false;
    }

    std::vector<std::string> idsToRemove;
    idsToRemove.reserve(indices.size());
    for (const int index : indices)
    {
        if (index < 0 || index >= static_cast<int>(availableCycleIds_.size()))
        {
            continue;
        }
        const auto &cycleId = availableCycleIds_[static_cast<size_t>(index)];
        if (std::find(idsToRemove.begin(), idsToRemove.end(), cycleId) == idsToRemove.end())
        {
            idsToRemove.push_back(cycleId);
        }
    }
    if (idsToRemove.empty())
    {
        return false;
    }

    const auto previous = makeHistoryState();
    return applyChangeAndRefresh([&]() {
        for (const auto &cycleId : idsToRemove)
        {
            std::erase(availableCycleIds_, cycleId);
            detectedCycleSpans_.erase(cycleId);
            correctedCycleSpans_.erase(cycleId);
            cycleCurations_.erase(cycleId);

            const auto cycleNumber = WorkflowChainManager::parseCycleIdFromLabel(cycleId);
            if (cycleNumber.has_value() && focusedCycleId_ == *cycleNumber)
            {
                focusedCycleId_ = core::constants::kNoCycleId;
            }
        }

        auto chainIds = chainManager_.chainCycleIds();
        std::erase_if(chainIds, [&idsToRemove](const std::string &cycleId) {
            return std::find(idsToRemove.begin(), idsToRemove.end(), cycleId) != idsToRemove.end();
        });
        chainManager_.setChainCycleIds(chainIds);
        detectionCycleCount_ = static_cast<int>(availableCycleIds_.size());
        historyManager_.push(previous);
        chainDirty_ = true;
        return true;
    });
}

bool WorkflowModel::editCycleBoundaries(const std::string &cycleId, int newStart, int newEnd,
                                        const bool recordHistory)
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return false;
    }

    if (newStart >= newEnd || newStart < 0)
    {
        return false;
    }

    const auto currentSpan = effectiveCycleSpan(cycleId);
    if (!currentSpan.has_value())
    {
        return false;
    }

    const auto sampleLimit = std::max(core::constants::kNoCycleId, analyzedSourceLengthSamples_);
    if (sampleLimit > core::constants::kNoCycleId && newEnd > sampleLimit)
    {
        return false;
    }
    if (sampleLimit > core::constants::kNoCycleId && newStart >= sampleLimit)
    {
        return false;
    }
    if (currentSpan->first == newStart && currentSpan->second == newEnd)
    {
        return false;
    }

    const auto previous = recordHistory ? std::optional<WorkflowHistoryState>{makeHistoryState()} : std::nullopt;
    return applyChangeAndRefresh([&]() {
        if (previous.has_value())
        {
            historyManager_.push(*previous);
        }
        const auto detected = detectedCycleSpans_.find(cycleId);
        if (detected != detectedCycleSpans_.end() && detected->second == std::pair{newStart, newEnd})
        {
            correctedCycleSpans_.erase(cycleId);
        }
        else
        {
            correctedCycleSpans_[cycleId] = {newStart, newEnd};
        }
        chainDirty_ = true;
        return true;
    });
}

std::vector<int> WorkflowModel::getCycleBoundaries(int cycleIndex) const
{
    if (cycleIndex < 0 || cycleIndex >= static_cast<int>(availableCycleIds_.size()))
    {
        return {};
    }

    const auto span = effectiveCycleSpan(availableCycleIds_[static_cast<size_t>(cycleIndex)]);
    if (span.has_value())
    {
        return {span->first, span->second};
    }
    return {};
}

CycleCuration WorkflowModel::getCycleCuration(const std::string &cycleId) const
{
    if (const auto found = cycleCurations_.find(cycleId); found != cycleCurations_.end())
    {
        return found->second;
    }
    return {};
}

void WorkflowModel::setCycleQuality(const std::vector<std::string> &cycleIds, const bool isGood)
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return;
    }
    std::vector<std::string> validIds;
    validIds.reserve(cycleIds.size());
    for (const auto &cycleId : cycleIds)
    {
        if (std::find(availableCycleIds_.begin(), availableCycleIds_.end(), cycleId) != availableCycleIds_.end() &&
            std::find(validIds.begin(), validIds.end(), cycleId) == validIds.end())
        {
            const auto current = cycleCurations_.find(cycleId);
            if (current == cycleCurations_.end() || current->second.isGood != isGood)
            {
                validIds.push_back(cycleId);
            }
        }
    }
    if (validIds.empty())
    {
        return;
    }

    const auto previous = makeHistoryState();
    for (const auto &cycleId : validIds)
    {
        auto &curation = cycleCurations_[cycleId];
        curation.isGood = isGood;
    }
    historyManager_.push(previous);
    rebuildStatus();
}

void WorkflowModel::setCycleNotes(const std::string &cycleId, std::string notes)
{
    if (runtimeState_ != RuntimeState::Idle || detectedCycleSpans_.find(cycleId) == detectedCycleSpans_.end())
    {
        return;
    }
    const auto current = getCycleCuration(cycleId);
    if (current.notes == notes)
    {
        return;
    }

    const auto previous = makeHistoryState();
    auto &curation = cycleCurations_[cycleId];
    curation.notes = std::move(notes);
    historyManager_.push(previous);
    rebuildStatus();
}

std::string WorkflowModel::getCycleId(int cycleIndex) const
{
    if (cycleIndex < 0 || cycleIndex >= static_cast<int>(availableCycleIds_.size()))
    {
        return "";
    }
    return availableCycleIds_[cycleIndex];
}

bool WorkflowModel::performChainEdit(std::function<bool()> editAction)
{
    if (runtimeState_ != RuntimeState::Idle)
    {
        return false;
    }

    const auto beforeEdit = makeHistoryState();
    if (!editAction())
    {
        return false;
    }

    return applyChangeAndRefresh([&]() {
        historyManager_.push(beforeEdit);
        chainDirty_ = true;
        return true;
    });
}

template <typename UpdateFunc>
bool WorkflowModel::updateSettings(UpdateFunc updateFunc)
{
    const auto result = updateFunc(settingsManager_);
    if (!result)
    {
        return false;
    }
    refreshStatus();
    return true;
}

template <typename UpdateFunc, typename PostUpdateFunc>
bool WorkflowModel::updateSettings(UpdateFunc updateFunc, PostUpdateFunc postUpdateFunc)
{
    const auto result = updateFunc(settingsManager_);
    if (!result)
    {
        return false;
    }
    postUpdateFunc();
    refreshStatus();
    return true;
}

void WorkflowModel::stopPreviewForWorker()
{
    previewManager_.stopPreviewForWorker();
}

void WorkflowModel::resetSourceDerivedState(const bool clearHistory) noexcept
{
    sourceLoadFailure_.clear();
    loadedSourceSampleRate_ = 0.0;
    sourceLengthSamples_ = core::constants::kNoCycleId;
    resetAnalysisRegion();
    clearAnalysisResults(clearHistory);
}

void WorkflowModel::clearAnalysisResults(const bool clearHistory) noexcept
{
    selectionSummary_.clear();
    detectedCycleSpans_.clear();
    correctedCycleSpans_.clear();
    cycleCurations_.clear();
    hasDetectionResults_ = false;
    detectionCycleCount_ = core::constants::kNoCycleId;
    availableCycleIds_.clear();
    selectedCycleIds_.clear();
    chainManager_.clear();
    if (clearHistory)
    {
        historyManager_.clear();
    }
    chainDirty_ = false;
    analyzedSourceLengthSamples_ = core::constants::kNoCycleId;
    focusedCycleId_ = core::constants::kNoCycleId;
    resetFrameViewViewports();
}

void WorkflowModel::captureCommittedSnapshot()
{
    committedSnapshot_ = Snapshot{
        importManager_.activeSource(), importManager_.queuedSources(), availableCycleIds_,
        selectedCycleIds_, chainManager_.chainCycleIds(),
        settingsManager_.snapshot(),
        hasDetectionResults_, chainDirty_, focusedCycleId_, viewportManager_.detectViewport(),
        viewportManager_.libraryViewport(), viewportManager_.exportViewport(),
        auxStateManager_.analysisRegion(), detectedCycleSpans_, correctedCycleSpans_, cycleCurations_,
        analyzedSourceLengthSamples_, sourceLengthSamples_,
        settingsManager_.tierState()};
}

void WorkflowModel::restoreCommittedSnapshot()
{
    importManager_.restoreSourceState(committedSnapshot_.activeSource, committedSnapshot_.queuedSources);
    availableCycleIds_ = committedSnapshot_.availableCycleIds;
    selectedCycleIds_ = committedSnapshot_.selectedCycleIds;
    chainManager_.setChainCycleIds(committedSnapshot_.chainCycleIds);
    settingsManager_.restoreFromSnapshot(committedSnapshot_.runtimeSettings);
    hasDetectionResults_ = committedSnapshot_.hasDetectionResults;
    chainDirty_ = committedSnapshot_.chainDirty;
    focusedCycleId_ = committedSnapshot_.focusedCycleId;
    viewportManager_.setDetectViewport(committedSnapshot_.detectViewport);
    viewportManager_.setLibraryViewport(committedSnapshot_.libraryViewport);
    viewportManager_.setExportViewport(committedSnapshot_.exportViewport);
    auxStateManager_.restoreAnalysisRegion(committedSnapshot_.analysisRegion);
    detectedCycleSpans_ = committedSnapshot_.detectedCycleSpans;
    correctedCycleSpans_ = committedSnapshot_.correctedCycleSpans;
    cycleCurations_ = committedSnapshot_.cycleCurations;
    analyzedSourceLengthSamples_ = committedSnapshot_.analyzedSourceLengthSamples;
    sourceLengthSamples_ = committedSnapshot_.sourceLengthSamples;
    settingsManager_.setTierState(committedSnapshot_.tierState);
    detectionCycleCount_ = static_cast<int>(availableCycleIds_.size());
}

WorkflowHistoryState WorkflowModel::makeHistoryState() const
{
    return WorkflowHistoryState{
        chainManager_.chainCycleIds(),
        selectedCycleIds_,
        settingsManager_.snapshot(),
        chainDirty_,
        focusedCycleId_,
        settingsManager_.tierState(),
        availableCycleIds_,
        detectedCycleSpans_,
        correctedCycleSpans_,
        cycleCurations_
    };
}

void WorkflowModel::restoreHistoryState(const WorkflowHistoryState &state)
{
    chainManager_.setChainCycleIds(state.chainCycleIds);
    selectedCycleIds_ = state.selectedCycleIds;
    availableCycleIds_ = state.availableCycleIds;
    detectedCycleSpans_ = state.detectedCycleSpans;
    correctedCycleSpans_ = state.correctedCycleSpans;
    cycleCurations_ = state.cycleCurations;
    settingsManager_.restoreFromSnapshot(state.runtimeSettings);
    chainDirty_ = state.chainDirty;
    focusedCycleId_ = state.focusedCycleId;
    settingsManager_.setTierState(state.tierState);
    detectionCycleCount_ = static_cast<int>(availableCycleIds_.size());
}

bool WorkflowModel::canExportFromChain() const noexcept
{
    const auto targetCount = settingsManager_.selectionSettings().targetCount;
    if (!core::constants::isSupportedExportFrameCount(targetCount))
    {
        return false;
    }
    return static_cast<int>(chainManager_.chainCycleIds().size()) >= targetCount;
}

WorkflowNavigator::TabEligibility WorkflowModel::tabEligibility() const noexcept
{
    WorkflowNavigator::TabEligibility eligibility;
    eligibility.hasSource = !importManager_.activeSource().empty();
    eligibility.hasDetectionResults = hasDetectionResults_;
    eligibility.hasChainContent = !chainManager_.chainCycleIds().empty();
    return eligibility;
}

int WorkflowModel::maxChainMultiplier() const noexcept
{
    return core::constants::computeMaxVisibleChainMultiplier(availableUniqueCycleCount(),
                                                             settingsManager_.selectionSettings().targetCount);
}

int WorkflowModel::effectiveChainMultiplier() const noexcept
{
    return maxChainMultiplier();
}

int WorkflowModel::availableUniqueCycleCount() const noexcept
{
    const auto pickable = std::ranges::count_if(
        availableCycleIds_, [this](const std::string &id) { return getCycleCuration(id).isGood; });
    return std::max(static_cast<int>(pickable), static_cast<int>(chainManager_.chainCycleIds().size()));
}

bool WorkflowModel::selectTabInternal(const WorkflowTab tab) noexcept
{
    return navigator_.selectTab(tab, tabEligibility(), currentTab_);
}

void WorkflowModel::addRecoverableDiagnostic(std::string message)
{
    if (message.empty())
    {
        return;
    }
    recoverableUxDiagnostics_.push_back(std::move(message));
    if (recoverableUxDiagnostics_.size() > kRecoverableDiagnosticsLimit)
    {
        recoverableUxDiagnostics_.erase(
            recoverableUxDiagnostics_.begin(),
            recoverableUxDiagnostics_.begin() +
                static_cast<std::ptrdiff_t>(recoverableUxDiagnostics_.size() - kRecoverableDiagnosticsLimit));
    }
}

void WorkflowModel::rebuildStatus()
{
    status_.runtimeState = runtimeState_;

    std::ostringstream statusLine;
    statusLine << "State: " << toString(runtimeState_) << " | Cycles: " << detectionCycleCount_ << " | In chain: "
               << chainManager_.chainCycleIds().size();
    status_.statusLine = statusLine.str();

    std::ostringstream detail;
    detail << "Audio: ";
    if (previewManager_.preview().deviceSampleRate > kMinSampleRateHz)
    {
        detail << previewManager_.preview().deviceSampleRate * kDisplaySampleRateKhz << " kHz";
    }
    else
    {
        detail << kStatusAudioPending;
    }
    if (previewManager_.preview().active)
    {
        detail << " | " << kStatusPreviewActive;
    }
    else if (!previewManager_.preview().runtimeMessage.empty())
    {
        detail << " | " << previewManager_.preview().runtimeMessage;
    }
    status_.detailLine = detail.str();
    if (!recoverableUxDiagnostics_.empty())
    {
        status_.detailLine += " | Recoverable diagnostics: " +
                              std::to_string(recoverableUxDiagnostics_.size());
    }

    status_.importGuidance = importManager_.activeSource().empty() ? kImportPrompt : kImportReadyPrompt;
    if (!sourceLoadFailure_.empty())
    {
        status_.importGuidance = sourceLoadFailure_;
    }
    if (importManager_.hasBusyDropFeedback())
    {
        status_.importGuidance = kImportBusyPrompt;
    }

    status_.detectGuidance = !importManager_.activeSource().empty()
                                 ? (hasDetectionResults_ ? kDetectReadyPrompt : kDetectAnalyzePrompt)
                                 : kDetectBlockedPrompt;
    if (lastError_.has_value() &&
        (lastError_->code == core::ErrorCode::NotEnoughCyclesAfterDetection ||
         lastError_->code == core::ErrorCode::UnderfilledSelectionExportBlocked ||
         currentOperation_ == WorkerOperation::Analyze ||
         currentOperation_ == WorkerOperation::Reextract))
    {
        status_.detectGuidance = !lastErrorDetail_.empty() ? lastErrorDetail_ : lastError_->message;
    }

    status_.libraryGuidance = availableCycleIds_.empty() ? kLibraryEmptyPrompt : kLibraryReadyPrompt;

    status_.exportGuidance = exportReadinessMessage();
    if (!selectionSummary_.empty() && !chainDirty_)
    {
        status_.exportGuidance += " " + selectionSummary_;
        if (!lastError_)
        {
            status_.detectGuidance = selectionSummary_;
        }
    }
    if (lastError_.has_value() &&
        lastError_->code == core::ErrorCode::UnderfilledSelectionExportBlocked)
    {
        status_.exportGuidance = lastError_->message;
        status_.exportGuidance += " ";
        status_.exportGuidance += underfillDiagnostics();
    }
}

std::string_view toString(const RuntimeState state) noexcept
{
    switch (state)
    {
    case RuntimeState::Idle:
        return "IDLE";
    case RuntimeState::Running:
        return "RUNNING";
    case RuntimeState::Canceling:
        return "CANCELING";
    }

    return "IDLE";
}

namespace {
[[nodiscard]] int64_t nowEpochMs() noexcept
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

constexpr double kPerFileStateMinSampleRateHz = 0.0;
constexpr float kPerFileStateDefaultDetectZoomLevel = 1.0f;
constexpr int64_t kHoursPerDay = 24;
}

void WorkflowModel::saveCurrentFileState(const double sampleRate,
                                         const std::optional<bool> usesPresetDuration,
                                         const std::optional<int> presetDurationSeconds)
{
    const auto &activeSource = importManager_.activeSource();
    if (activeSource.empty() || sampleRate <= kPerFileStateMinSampleRateHz)
    {
        return;
    }

    auto snapshot = liveRegionSnapshot(sampleRate);

    if (const auto it = std::find_if(perFileWorkflowStates_.begin(), perFileWorkflowStates_.end(),
                                     [&activeSource](const PerFileWorkflowState &entry) {
                                         return entry.sourcePath == activeSource;
                                     });
        it != perFileWorkflowStates_.end())
    {
        snapshot.usesPresetDuration = it->region.usesPresetDuration;
        snapshot.presetDurationSeconds = it->region.presetDurationSeconds;
    }

    if (usesPresetDuration.has_value())
    {
        snapshot.usesPresetDuration = *usesPresetDuration;
    }
    if (presetDurationSeconds.has_value())
    {
        snapshot.presetDurationSeconds = *presetDurationSeconds;
    }

    snapshot.validateAndApplyDefaults();

    upsertPerFileStateEntry(activeSource, snapshot);
}

WorkingRegionSnapshot WorkflowModel::workingRegionSnapshot(const double sampleRate) const noexcept
{
    if (const auto saved = currentFileWorkingRegionSnapshot())
    {
        return *saved;
    }
    return liveRegionSnapshot(sampleRate);
}

WorkingRegionSnapshot WorkflowModel::liveRegionSnapshot(const double sampleRate) const noexcept
{
    WorkingRegionSnapshot snapshot{};
    if (sampleRate > kPerFileStateMinSampleRateHz)
    {
        const auto region = auxStateManager_.analysisRegion();
        snapshot.regionStartSeconds = static_cast<double>(region.startSample) / sampleRate;
        snapshot.regionEndSeconds = static_cast<double>(region.endSample) / sampleRate;
        snapshot.regionEnabled = region.enabled;
        snapshot.viewportStartSeconds = snapshot.regionStartSeconds;
        snapshot.viewportEndSeconds = snapshot.regionEndSeconds;
    }
    snapshot.validateAndApplyDefaults();
    return snapshot;
}

void WorkflowModel::restoreCurrentFileState(const double sampleRate, const int sourceLengthSamples)
{
    const auto &activeSource = importManager_.activeSource();
    if (activeSource.empty() || sampleRate <= kPerFileStateMinSampleRateHz)
    {
        return;
    }

    sourceLengthSamples_ = std::max(core::constants::kNoCycleId, sourceLengthSamples);
    loadedSourceSampleRate_ = sampleRate;

    auto *entry = findPerFileStateEntry(activeSource);
    if (!entry)
    {
        resetAnalysisRegion();
        return;
    }

    const auto &snapshot = entry->region;

    AnalysisRegion region{};
    region.startSample = static_cast<int>(std::llround(snapshot.regionStartSeconds * sampleRate));
    region.endSample = static_cast<int>(std::llround(snapshot.regionEndSeconds * sampleRate));
    region.startSample = std::max(core::constants::kNoCycleId, region.startSample);
    region.endSample = std::max(region.startSample, region.endSample);
    region.enabled = snapshot.regionEnabled && region.endSample > region.startSample;

    static_cast<void>(setAnalysisRegion(region, sourceLengthSamples_));
    static_cast<void>(setAnalysisRegionEnabled(region.enabled));

    FrameViewViewportState viewport{};
    viewport.zoomLevel = kPerFileStateDefaultDetectZoomLevel;
    viewport.scrollOffset =
        std::max(core::constants::kNoCycleId, static_cast<int>(std::llround(snapshot.viewportStartSeconds * sampleRate)));
    viewportManager_.setDetectViewport(viewport);
}

const std::vector<PerFileWorkflowState> &WorkflowModel::perFileWorkflowStates() const noexcept
{
    return perFileWorkflowStates_;
}

std::optional<WorkingRegionSnapshot> WorkflowModel::currentFileWorkingRegionSnapshot() const noexcept
{
    const auto &sourcePath = importManager_.activeSource();
    if (sourcePath.empty())
    {
        return std::nullopt;
    }

    const auto it = std::find_if(
        perFileWorkflowStates_.begin(),
        perFileWorkflowStates_.end(),
        [&sourcePath](const PerFileWorkflowState &entry)
        {
            return entry.sourcePath == sourcePath;
        });

    if (it == perFileWorkflowStates_.end())
    {
        return std::nullopt;
    }

    return it->region;
}

void WorkflowModel::restorePerFileWorkflowStates(const std::vector<PerFileWorkflowState> &states)
{
    perFileWorkflowStates_ = states;
}

void WorkflowModel::restorePerFileWorkflowStateForSessionRecovery(const std::filesystem::path &sourcePath,
                                                                  const WorkingRegionSnapshot &region)
{
    const int64_t currentTime = nowEpochMs();
    auto it = std::find_if(
        perFileWorkflowStates_.begin(),
        perFileWorkflowStates_.end(),
        [&sourcePath](const PerFileWorkflowState &entry)
        {
            return entry.sourcePath == sourcePath;
        });

    if (it != perFileWorkflowStates_.end())
    {
        it->region = region;
        it->updatedAtEpochMs = currentTime;
        it->available = true;
        return;
    }
    perFileWorkflowStates_.push_back(PerFileWorkflowState{sourcePath, region, currentTime, true});
}

PerFileWorkflowState *WorkflowModel::findPerFileStateEntry(const std::filesystem::path &sourcePath) noexcept
{
    auto it = std::find_if(
        perFileWorkflowStates_.begin(),
        perFileWorkflowStates_.end(),
        [&sourcePath](const PerFileWorkflowState &entry)
        {
            return entry.sourcePath == sourcePath;
        });

    if (it == perFileWorkflowStates_.end())
    {
        return nullptr;
    }

    it->updatedAtEpochMs = nowEpochMs();
    return &(*it);
}

void WorkflowModel::upsertPerFileStateEntry(const std::filesystem::path &sourcePath,
                                            const WorkingRegionSnapshot &region)
{
    auto it = std::find_if(
        perFileWorkflowStates_.begin(),
        perFileWorkflowStates_.end(),
        [&sourcePath](const PerFileWorkflowState &entry)
        {
            return entry.sourcePath == sourcePath;
        });

    const int64_t currentTime = nowEpochMs();

    if (it != perFileWorkflowStates_.end())
    {
        it->region = region;
        it->updatedAtEpochMs = currentTime;
        it->available = true;
        return;
    }

    constexpr int64_t kMillisPerDay = std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::hours{kHoursPerDay})
                                          .count();
    const int64_t staleThresholdMs =
        currentTime - (static_cast<int64_t>(pipeline::kStaleEntryRetentionDays) * kMillisPerDay);

    perFileWorkflowStates_.erase(
        std::remove_if(
            perFileWorkflowStates_.begin(),
            perFileWorkflowStates_.end(),
            [staleThresholdMs](const PerFileWorkflowState &entry)
            {
                return !entry.available && entry.updatedAtEpochMs < staleThresholdMs;
            }),
        perFileWorkflowStates_.end());

    while (perFileWorkflowStates_.size() >= pipeline::kMaxPerFileWorkflowStates)
    {
        const auto unavailableIt = std::min_element(
            perFileWorkflowStates_.begin(),
            perFileWorkflowStates_.end(),
            [](const PerFileWorkflowState &a, const PerFileWorkflowState &b)
            {
                if (a.available != b.available)
                {
                    return !a.available && b.available;
                }
                if (a.updatedAtEpochMs != b.updatedAtEpochMs)
                {
                    return a.updatedAtEpochMs < b.updatedAtEpochMs;
                }
                return a.sourcePath < b.sourcePath;
            });

        if (unavailableIt == perFileWorkflowStates_.end())
        {
            break;
        }

        perFileWorkflowStates_.erase(unavailableIt);
    }
    perFileWorkflowStates_.push_back(PerFileWorkflowState{sourcePath, region, currentTime, true});
}

}
