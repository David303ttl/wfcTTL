// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_aux_state_manager.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <juce_core/juce_core.h>

#include "core/constants.h"
#include "core/json.h"
#include "ui/shortcut_bindings.h"

namespace david303ttl::wfcTTL::ui {

namespace {

constexpr int kAnalysisRegionMinSample = 0;
constexpr int kAnalysisRegionMinLength = 1;
constexpr double kDefaultBoundsSeconds = 0.0;

constexpr int kPresetDuration15 = 15;
constexpr int kPresetDuration30 = 30;
constexpr int kPresetDuration60 = 60;

constexpr int kDefaultPresetDuration = kPresetDuration30;

constexpr char kRegionStartSecondsKey[] = "region_start_seconds";
constexpr char kRegionEndSecondsKey[] = "region_end_seconds";
constexpr char kRegionEnabledKey[] = "region_enabled";
constexpr char kUsesPresetDurationKey[] = "uses_preset_duration";
constexpr char kPresetDurationSecondsKey[] = "preset_duration_seconds";
constexpr char kViewportStartSecondsKey[] = "viewport_start_seconds";
constexpr char kViewportEndSecondsKey[] = "viewport_end_seconds";

[[nodiscard]] bool isFiniteNonNegative(const double value) noexcept
{
    return std::isfinite(value) && value >= 0.0;
}

void normalizeSecondsBounds(double& startSeconds, double& endSeconds) noexcept
{
    if (!std::isfinite(startSeconds) || startSeconds < kDefaultBoundsSeconds)
    {
        startSeconds = kDefaultBoundsSeconds;
    }

    if (!std::isfinite(endSeconds) || endSeconds < kDefaultBoundsSeconds)
    {
        endSeconds = kDefaultBoundsSeconds;
    }

    if (startSeconds > endSeconds)
    {
        std::swap(startSeconds, endSeconds);
    }
}

}

bool WorkingRegionSnapshot::isValidPresetDuration(const int seconds) noexcept
{
    return seconds == kPresetDuration15 || seconds == kPresetDuration30 || seconds == kPresetDuration60;
}

void WorkingRegionSnapshot::validateAndApplyDefaults() noexcept
{
    normalizeSecondsBounds(regionStartSeconds, regionEndSeconds);

    if (!isValidPresetDuration(presetDurationSeconds))
    {
        presetDurationSeconds = kDefaultPresetDuration;
    }

    normalizeSecondsBounds(viewportStartSeconds, viewportEndSeconds);
}

juce::var WorkingRegionSnapshot::toVar() const
{
    auto object = core::json::makeObject();
    core::json::set(object, kRegionStartSecondsKey, regionStartSeconds);
    core::json::set(object, kRegionEndSecondsKey, regionEndSeconds);
    core::json::set(object, kRegionEnabledKey, regionEnabled);
    core::json::set(object, kUsesPresetDurationKey, usesPresetDuration);
    core::json::set(object, kPresetDurationSecondsKey, presetDurationSeconds);
    core::json::set(object, kViewportStartSecondsKey, viewportStartSeconds);
    core::json::set(object, kViewportEndSecondsKey, viewportEndSeconds);
    return object;
}

WorkingRegionSnapshot WorkingRegionSnapshot::read(const core::json::Reader &reader)
{
    WorkingRegionSnapshot snapshot;
    snapshot.regionStartSeconds = reader.real(kRegionStartSecondsKey);
    snapshot.regionEndSeconds = reader.real(kRegionEndSecondsKey);
    snapshot.regionEnabled = reader.boolean(kRegionEnabledKey);
    snapshot.usesPresetDuration = reader.boolean(kUsesPresetDurationKey);
    snapshot.presetDurationSeconds = reader.integer(kPresetDurationSecondsKey);
    snapshot.viewportStartSeconds = reader.real(kViewportStartSecondsKey);
    snapshot.viewportEndSeconds = reader.real(kViewportEndSecondsKey);
    snapshot.validateAndApplyDefaults();
    return snapshot;
}

namespace {

[[nodiscard]] AnalysisRegion clampAnalysisRegion(const AnalysisRegion& region,
                                                 const int sourceLengthSamples) noexcept
{
    const auto maxSample = std::max(kAnalysisRegionMinSample, sourceLengthSamples);
    AnalysisRegion clamped = region;
    if (maxSample <= kAnalysisRegionMinSample)
    {
        clamped.startSample = kAnalysisRegionMinSample;
        clamped.endSample = kAnalysisRegionMinSample;
        clamped.enabled = false;
        return clamped;
    }

    if (clamped.startSample == kAnalysisRegionMinSample && clamped.endSample == kAnalysisRegionMinSample)
    {
        clamped.endSample = maxSample;
        return clamped;
    }

    clamped.startSample = std::clamp(clamped.startSample, kAnalysisRegionMinSample, maxSample - kAnalysisRegionMinLength);
    clamped.endSample = std::clamp(clamped.endSample, clamped.startSample + kAnalysisRegionMinLength, maxSample);
    return clamped;
}

}

const std::optional<CrashNotice>& WorkflowAuxStateManager::crashNotice() const noexcept
{
    return crashNotice_;
}

bool WorkflowAuxStateManager::showCrashNotice(std::string crashId, std::string timestamp,
                                              std::string causeSummary, std::filesystem::path diagnosticsPath)
{
    if (crashNotice_ && crashNotice_->crashId == crashId && crashNotice_->dismissed)
    {
        return false;
    }

    crashNotice_ = CrashNotice{std::move(crashId), std::move(timestamp), std::move(causeSummary),
                               std::move(diagnosticsPath), false};
    return true;
}

bool WorkflowAuxStateManager::dismissCrashNotice(const std::string& crashId) noexcept
{
    if (crashNotice_ && crashNotice_->crashId == crashId)
    {
        crashNotice_->dismissed = true;
        return true;
    }
    return false;
}

AnalysisRegion WorkflowAuxStateManager::analysisRegion() const noexcept
{
    return analysisRegion_;
}

void WorkflowAuxStateManager::resetAnalysisRegion() noexcept
{
    analysisRegion_ = AnalysisRegion{};
}

bool WorkflowAuxStateManager::setAnalysisRegion(const AnalysisRegion& region, const int sourceLengthSamples) noexcept
{
    const auto clamped = clampAnalysisRegion(region, sourceLengthSamples);
    if (clamped.startSample == analysisRegion_.startSample && clamped.endSample == analysisRegion_.endSample &&
        clamped.enabled == analysisRegion_.enabled)
    {
        return false;
    }
    analysisRegion_ = clamped;
    return true;
}

bool WorkflowAuxStateManager::setAnalysisRegionEnabled(const bool enabled) noexcept
{
    if (analysisRegion_.enabled == enabled)
    {
        return false;
    }
    analysisRegion_.enabled = enabled;
    return true;
}

void WorkflowAuxStateManager::restoreAnalysisRegion(const AnalysisRegion& region) noexcept
{
    analysisRegion_ = region;
}

bool WorkflowAuxStateManager::isActionEnabled(const ShortcutAction action, const bool runtimeIdle,
                                              const bool runtimeRunning, const bool hasActiveSource,
                                              const bool previewActive, const int focusedCycleId,
                                              const bool canExportFromChain,
                                              const bool hasDetectionResults, const bool canUndo,
                                              const bool canRedo) const noexcept
{
    switch (action)
    {
    case ShortcutAction::None:
        return false;
    case ShortcutAction::ImportFiles:
        return runtimeIdle;
    case ShortcutAction::Analyze:
        return runtimeIdle && hasActiveSource;
    case ShortcutAction::Cancel:
        return runtimeRunning;
    case ShortcutAction::TogglePreview:
        return (runtimeIdle && focusedCycleId > core::constants::kNoCycleId) || previewActive;
    case ShortcutAction::Export:
        return runtimeIdle && canExportFromChain;
    case ShortcutAction::Repick:
        return runtimeIdle && hasDetectionResults;
    case ShortcutAction::GenerateChainSet:
        return runtimeIdle && hasDetectionResults;
    case ShortcutAction::Undo:
        return runtimeIdle && canUndo;
    case ShortcutAction::Redo:
        return runtimeIdle && canRedo;
    case ShortcutAction::OpenDeviceSettings:
        return runtimeIdle;
    case ShortcutAction::IncludeCycle:
    case ShortcutAction::ExcludeCycle:
        return runtimeIdle && hasDetectionResults;
    case ShortcutAction::ZoomIn:
    case ShortcutAction::ZoomOut:
    case ShortcutAction::ShowImportTab:
    case ShortcutAction::ShowDetectTab:
    case ShortcutAction::ShowLibraryTab:
    case ShortcutAction::ShowExportTab:
    case ShortcutAction::SelectAllCycles:
        return true;
    }

    return false;
}

ShortcutAction WorkflowAuxStateManager::resolveShortcut(const bool ctrl, const bool shift,
                                                        const bool textInputFocused,
                                                        const int keyCode) const noexcept
{
    const auto key = keyCode >= 'a' && keyCode <= 'z' ? keyCode - 'a' + 'A' : keyCode;
    for (const auto &binding : kShortcutBindings)
    {
        if (binding.keyCode == key && binding.ctrl == ctrl && binding.shift == shift &&
            (!textInputFocused || binding.activeInTextInput))
        {
            return binding.action;
        }
    }
    return ShortcutAction::None;
}

}
