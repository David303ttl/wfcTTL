// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_AUX_STATE_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_AUX_STATE_MANAGER_H

#include <filesystem>
#include <optional>
#include <string>

#include "ui/workflow_viewport_types.h"

namespace juce {
class var;
}

namespace david303ttl::wfcTTL::core::json {
class Reader;
}

namespace david303ttl::wfcTTL::ui {

enum class ShortcutAction
{
    None,
    ImportFiles,
    Analyze,
    Cancel,
    TogglePreview,
    Export,
    Repick,
    GenerateChainSet,
    Undo,
    Redo,
    OpenDeviceSettings,
    ZoomIn,
    ZoomOut,
    IncludeCycle,
    ExcludeCycle,
    ShowImportTab,
    ShowDetectTab,
    ShowLibraryTab,
    ShowExportTab,
    SelectAllCycles
};

struct AnalysisRegion
{
    int startSample{0};
    int endSample{0};
    bool enabled{false};
};

struct WorkingRegionSnapshot
{
    bool operator==(const WorkingRegionSnapshot &) const = default;

    double regionStartSeconds{0.0};

    double regionEndSeconds{0.0};

    bool regionEnabled{false};

    bool usesPresetDuration{true};

    int presetDurationSeconds{30};

    double viewportStartSeconds{0.0};

    double viewportEndSeconds{0.0};

    [[nodiscard]] static bool isValidPresetDuration(int seconds) noexcept;

    void validateAndApplyDefaults() noexcept;

    [[nodiscard]] juce::var toVar() const;

    [[nodiscard]] static WorkingRegionSnapshot read(const core::json::Reader &reader);

};

class WorkflowAuxStateManager
{
  public:
    [[nodiscard]] const std::optional<CrashNotice>& crashNotice() const noexcept;
    [[nodiscard]] bool showCrashNotice(std::string crashId, std::string timestamp, std::string causeSummary,
                                       std::filesystem::path diagnosticsPath);
    [[nodiscard]] bool dismissCrashNotice(const std::string& crashId) noexcept;
    [[nodiscard]] AnalysisRegion analysisRegion() const noexcept;
    void resetAnalysisRegion() noexcept;
    [[nodiscard]] bool setAnalysisRegion(const AnalysisRegion& region, int sourceLengthSamples) noexcept;
    [[nodiscard]] bool setAnalysisRegionEnabled(bool enabled) noexcept;
    void restoreAnalysisRegion(const AnalysisRegion& region) noexcept;
    [[nodiscard]] bool isActionEnabled(ShortcutAction action, bool runtimeIdle, bool runtimeRunning,
                                       bool hasActiveSource, bool previewActive, int focusedCycleId,
                                       bool canExportFromChain, bool hasDetectionResults,
                                       bool canUndo, bool canRedo) const noexcept;
    [[nodiscard]] ShortcutAction resolveShortcut(bool ctrl, bool shift, bool textInputFocused,
                                                 int keyCode) const noexcept;

  private:
    std::optional<CrashNotice> crashNotice_{};
    AnalysisRegion analysisRegion_{};
};

}

#endif
