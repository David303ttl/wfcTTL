// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_EXPORT_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_EXPORT_PORT_H

#include <string>

#include "ui/runtime_settings.h"
#include "ui/workflow_types.h"
#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowExportPort
{
  public:
    virtual ~IWorkflowExportPort() = default;

    [[nodiscard]] virtual RuntimeSettingsSnapshot createSettingsSnapshot() const noexcept = 0;
    [[nodiscard]] virtual const DetectionSettings &detectionSettings() const noexcept = 0;
    [[nodiscard]] virtual const SelectionSettings &selectionSettings() const noexcept = 0;
    [[nodiscard]] virtual const ExportSettings &exportSettings() const noexcept = 0;

    [[nodiscard]] virtual bool setDetectionSettings(const DetectionSettings &settings) noexcept = 0;
    [[nodiscard]] virtual bool setSelectionSettings(const SelectionSettings &settings) noexcept = 0;
    [[nodiscard]] virtual bool setExportSettings(const ExportSettings &settings) noexcept = 0;
    [[nodiscard]] virtual bool setPipelineSettings(const DetectionSettings &detection,
                                                   const SelectionSettings &selection,
                                                   const ExportSettings &exportSettings) noexcept = 0;
    virtual void resetSettingsToDefaults() noexcept = 0;

    [[nodiscard]] virtual SettingsTier getCurrentTier(ProductTab tab) const noexcept = 0;
    virtual void setCurrentTier(ProductTab tab, SettingsTier tier) noexcept = 0;

    [[nodiscard]] virtual TierState getTierState() const noexcept = 0;
    virtual void setTierState(const TierState &state) noexcept = 0;
    virtual void resetTierState() noexcept = 0;

    [[nodiscard]] virtual std::string exportReadinessMessage() const = 0;
    [[nodiscard]] virtual std::string underfillDiagnostics() const = 0;

    [[nodiscard]] virtual FrameViewViewportState exportViewport() const noexcept = 0;
    virtual void setExportViewport(const FrameViewViewportState &viewport) noexcept = 0;
};

}

#endif
