// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_MODEL_H
#define DAVID303TTL_WFCTTL_UI_TABS_DETECT_DETECT_MODEL_H

#include <functional>

#include "ui/runtime_settings.h"
#include "ui/tabs/detect/detect_constants.h"
#include "ui/workflow_ports/workflow_export_port.h"
#include "ui/workflow_ports/workflow_runtime_port.h"

namespace david303ttl::wfcTTL::ui::detect {

class DetectModel
{
public:
    explicit DetectModel(david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                         david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort);

    [[nodiscard]] DetectionSettings detectionSettings() const;

    bool setDetectionSettings(const DetectionSettings &settings);

    [[nodiscard]] SelectionSettings selectionSettings() const;

    bool setSelectionSettings(const SelectionSettings &settings);

    [[nodiscard]] SettingsTier currentTier() const;

    void setCurrentTier(SettingsTier tier);

    [[nodiscard]] bool isSectionExpanded(int sectionIndex) const;

    void setSectionExpanded(int sectionIndex, bool expanded);

    [[nodiscard]] float previewGainDb() const;

    void setPreviewGainDb(float gainDb);

    [[nodiscard]] bool isPreviewMuted() const;

    void setPreviewMuted(bool muted);

    [[nodiscard]] int targetFrameCount() const;

    void resetDetectionSettings();

    void resetSelectionSettings();

    std::function<void()> onDetectionSettingsChanged;
    std::function<void()> onSelectionSettingsChanged;
    std::function<void()> onTierChanged;
    std::function<void()> onSectionExpansionChanged;
    std::function<void()> onPreviewSettingsChanged;

private:
    david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort_;
    david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort_;

    bool sectionExpanded_[kDetectSectionCount]{};

};

}

#endif
