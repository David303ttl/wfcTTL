// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_SETTINGS_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_SETTINGS_MANAGER_H

#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui {

class WorkflowSettingsManager
{
  public:
    [[nodiscard]] RuntimeSettingsSnapshot snapshot() const noexcept;
    void restoreFromSnapshot(const RuntimeSettingsSnapshot& snapshot) noexcept;

    [[nodiscard]] const DetectionSettings& detectionSettings() const noexcept;
    [[nodiscard]] const SelectionSettings& selectionSettings() const noexcept;
    [[nodiscard]] const ExportSettings& exportSettings() const noexcept;
    [[nodiscard]] bool setDetectionSettings(const DetectionSettings& settings) noexcept;
    [[nodiscard]] bool setSelectionSettings(const SelectionSettings& settings) noexcept;
    [[nodiscard]] bool setExportSettings(const ExportSettings& settings) noexcept;
    [[nodiscard]] bool setPipelineSettings(const DetectionSettings& detection, const SelectionSettings& selection,
                                           const ExportSettings& exportSettings) noexcept;
    void resetToDefaults() noexcept;
    [[nodiscard]] ValidationResult validate() const noexcept;

    [[nodiscard]] SettingsTier currentTier(ProductTab tab) const noexcept;
    void setCurrentTier(ProductTab tab, SettingsTier tier) noexcept;
    [[nodiscard]] TierState tierState() const noexcept;
    void setTierState(const TierState& state) noexcept;
    void resetTierState() noexcept;

  private:
    RuntimeSettings runtimeSettings_{};
    TierState tierState_{};
};

}

#endif
