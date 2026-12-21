// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/detect/detect_model.h"

namespace david303ttl::wfcTTL::ui::detect {

DetectModel::DetectModel(david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                         david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort)
    : exportPort_(exportPort), runtimePort_(runtimePort)
{
}

DetectionSettings DetectModel::detectionSettings() const
{
    return exportPort_.detectionSettings();
}

bool DetectModel::setDetectionSettings(const DetectionSettings &settings)
{
    const bool result = exportPort_.setDetectionSettings(settings);
    if (result && onDetectionSettingsChanged)
    {
        onDetectionSettingsChanged();
    }
    return result;
}

SelectionSettings DetectModel::selectionSettings() const
{
    return exportPort_.selectionSettings();
}

bool DetectModel::setSelectionSettings(const SelectionSettings &settings)
{
    const bool result = exportPort_.setSelectionSettings(settings);
    if (result && onSelectionSettingsChanged)
    {
        onSelectionSettingsChanged();
    }
    return result;
}

SettingsTier DetectModel::currentTier() const
{
    return exportPort_.getCurrentTier(ProductTab::DetectAnalyze);
}

void DetectModel::setCurrentTier(SettingsTier tier)
{
    exportPort_.setCurrentTier(ProductTab::DetectAnalyze, tier);
    if (onTierChanged)
    {
        onTierChanged();
    }
}

bool DetectModel::isSectionExpanded(int sectionIndex) const
{
    if (sectionIndex >= 0 && sectionIndex < kDetectSectionCount)
    {
        return sectionExpanded_[sectionIndex];
    }
    return false;
}

void DetectModel::setSectionExpanded(int sectionIndex, bool expanded)
{
    if (sectionIndex >= 0 && sectionIndex < kDetectSectionCount)
    {
        if (sectionExpanded_[sectionIndex] != expanded)
        {
            sectionExpanded_[sectionIndex] = expanded;
            if (onSectionExpansionChanged)
            {
                onSectionExpansionChanged();
            }
        }
    }
}

float DetectModel::previewGainDb() const
{
    return runtimePort_.preview().gainDb;
}

void DetectModel::setPreviewGainDb(float gainDb)
{
    runtimePort_.setPreviewGainDb(gainDb);
    if (onPreviewSettingsChanged)
    {
        onPreviewSettingsChanged();
    }
}

bool DetectModel::isPreviewMuted() const
{
    return runtimePort_.preview().muted;
}

void DetectModel::setPreviewMuted(bool muted)
{
    runtimePort_.setPreviewMuted(muted);
    if (onPreviewSettingsChanged)
    {
        onPreviewSettingsChanged();
    }
}

int DetectModel::targetFrameCount() const
{
    return exportPort_.selectionSettings().targetCount;
}

void DetectModel::resetDetectionSettings()
{
    static_cast<void>(exportPort_.setDetectionSettings(DetectionSettings::defaults()));
    if (onDetectionSettingsChanged)
    {
        onDetectionSettingsChanged();
    }
}

void DetectModel::resetSelectionSettings()
{
    static_cast<void>(exportPort_.setSelectionSettings(SelectionSettings::defaults()));
    if (onSelectionSettingsChanged)
    {
        onSelectionSettingsChanged();
    }
}

}
