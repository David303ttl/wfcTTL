// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_settings_manager.h"

namespace david303ttl::wfcTTL::ui {

RuntimeSettingsSnapshot WorkflowSettingsManager::snapshot() const noexcept
{
    return runtimeSettings_.snapshot();
}

void WorkflowSettingsManager::restoreFromSnapshot(const RuntimeSettingsSnapshot& snapshot) noexcept
{
    runtimeSettings_.restoreFromSnapshot(snapshot);
}

const DetectionSettings& WorkflowSettingsManager::detectionSettings() const noexcept
{
    return runtimeSettings_.detection();
}

const SelectionSettings& WorkflowSettingsManager::selectionSettings() const noexcept
{
    return runtimeSettings_.selection();
}

const ExportSettings& WorkflowSettingsManager::exportSettings() const noexcept
{
    return runtimeSettings_.exportSettings();
}

bool WorkflowSettingsManager::setDetectionSettings(const DetectionSettings& settings) noexcept
{
    return runtimeSettings_.setDetectionSettings(settings);
}

bool WorkflowSettingsManager::setSelectionSettings(const SelectionSettings& settings) noexcept
{
    return runtimeSettings_.setSelectionSettings(settings);
}

bool WorkflowSettingsManager::setExportSettings(const ExportSettings& settings) noexcept
{
    return runtimeSettings_.setExportSettings(settings);
}

bool WorkflowSettingsManager::setPipelineSettings(const DetectionSettings& detection,
                                                  const SelectionSettings& selection,
                                                  const ExportSettings& exportSettings) noexcept
{
    return runtimeSettings_.setPipelineSettings(detection, selection, exportSettings);
}

void WorkflowSettingsManager::resetToDefaults() noexcept
{
    runtimeSettings_.resetToDefaults();
}

ValidationResult WorkflowSettingsManager::validate() const noexcept
{
    return runtimeSettings_.validate();
}

SettingsTier WorkflowSettingsManager::currentTier(const ProductTab tab) const noexcept
{
    switch (tab)
    {
    case ProductTab::DetectAnalyze:
        return tierState_.detectAnalyzeTier;
    case ProductTab::ChainExport:
        return tierState_.chainExportTier;
    }
    return SettingsTier::Basic;
}

void WorkflowSettingsManager::setCurrentTier(const ProductTab tab, const SettingsTier tier) noexcept
{
    switch (tab)
    {
    case ProductTab::DetectAnalyze:
        tierState_.detectAnalyzeTier = tier;
        break;
    case ProductTab::ChainExport:
        tierState_.chainExportTier = tier;
        break;
    }
}

TierState WorkflowSettingsManager::tierState() const noexcept
{
    return tierState_;
}

void WorkflowSettingsManager::setTierState(const TierState& state) noexcept
{
    tierState_ = state;
}

void WorkflowSettingsManager::resetTierState() noexcept
{
    tierState_ = TierState{};
}

}
