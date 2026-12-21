// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/runtime_settings_persistence.h"

#include <algorithm>
#include <chrono>


#include "core/diagnostic_log.h"
#include "pipeline/settings.h"
#include "ui/main-panel.h"

namespace david303ttl::wfcTTL::ui::helpers {

namespace {
constexpr wchar_t kSettingsFileName[] = L"settings.json";
constexpr char kDeviceUnavailable[] = "Saved preview output unavailable: ";
constexpr auto kMinSettingsPersistInterval = std::chrono::milliseconds(300);
constexpr long long kUninitializedPersistTimestamp = 0;

void refreshRecentFilesAvailability(WorkflowModel &workflow)
{
    for (const auto &entry : workflow.recentFiles())
    {
        std::error_code ec;
        const auto available = std::filesystem::exists(entry.path, ec) && !ec;
        workflow.markRecentFileAvailable(entry.path, available);
    }
}
}

void RuntimeSettingsPersistence::loadUserSettings(MainPanel &panel)
{
    const auto &appDataRoot = panel.appDataRoot();
    panel.settingsStartupDiagnosticsData().clear();
    panel.libraryFolderSettingData().clear();
    panel.exportFolderSettingData().clear();
    panel.libraryFilterPresetsData().clear();

    pipeline::SettingsStore store;
    const auto loaded = store.load(appDataRoot / kSettingsFileName);
    if (!loaded)
    {
        panel.settingsStartupDiagnosticsData().push_back("Settings load failed; runtime defaults are active.");
        panel.refreshLibraryIndexData();
        return;
    }

    static_cast<void>(panel.workflowModel().setPipelineSettings(
        loaded.value().settings.detection, loaded.value().settings.selection, loaded.value().settings.exportSettings));

    auto tierState = panel.workflowModel().getTierState();
    tierState.detectAnalyzeTier = loaded.value().settings.detectTabTier;
    tierState.chainExportTier = loaded.value().settings.exportTabTier;
    panel.workflowModel().setTierState(tierState);
    panel.workflowModel().setPreviewGainDb(loaded.value().settings.previewGainDb);
    panel.workflowModel().setPreviewMuted(loaded.value().settings.previewMuted);
    core::setInputLimits(loaded.value().settings.inputLimits);

    const auto &preferredId = loaded.value().settings.previewOutputDeviceId;
    if (!panel.previewCoordinator()->restoreOutputDevice(preferredId))
    {
        panel.settingsStartupDiagnosticsData().push_back(kDeviceUnavailable + preferredId);
    }

    panel.workflowModel().restoreRecentFiles(loaded.value().settings.recentFiles);
    refreshRecentFilesAvailability(panel.workflowModel());

    const auto activeSourcePath = loaded.value().settings.activeSourcePath;
    if (!activeSourcePath.empty())
    {
        std::error_code ec;
        const auto activeSourceExists = std::filesystem::exists(activeSourcePath, ec) && !ec;
        if (activeSourceExists)
        {
            std::vector<std::filesystem::path> preservedRecentOrder;
            preservedRecentOrder.reserve(panel.workflowModel().recentFiles().size());
            for (const auto &entry : panel.workflowModel().recentFiles())
            {
                preservedRecentOrder.push_back(entry.path);
            }

            panel.workflowModel().importSources({activeSourcePath});
            panel.workflowModel().restoreRecentFiles(preservedRecentOrder);
            refreshRecentFilesAvailability(panel.workflowModel());
        }
        else
        {
            panel.settingsStartupDiagnosticsData().push_back(
                "Warning: Active source from settings is unavailable; no source was reopened.");
        }
    }

    panel.libraryFolderSettingData() = loaded.value().settings.libraryFolder;
    panel.exportFolderSettingData() = loaded.value().settings.exportFolder;
    panel.libraryFilterPresetsData() = loaded.value().settings.libraryFilterPresets;

    const auto &loadResult = loaded.value();
    if (loadResult.usedDefaults)
    {
        panel.settingsStartupDiagnosticsData().push_back("Settings file missing, unreadable, or invalid schema; defaults loaded.");
    }
    if (loadResult.diagnostics.hasIssues())
    {
        panel.settingsStartupDiagnosticsData().push_back(loadResult.diagnostics.summary());
    }
    for (const auto &warning : loadResult.diagnostics.warnings)
    {
        panel.settingsStartupDiagnosticsData().push_back("Warning: " + warning);
    }
    for (const auto &error : loadResult.diagnostics.errors)
    {
        panel.settingsStartupDiagnosticsData().push_back("Error: " + error);
    }

    bool hadClampedSettings = false;
    for (const auto &fieldDiag : loadResult.diagnostics.fields)
    {
        hadClampedSettings = true;
        panel.settingsStartupDiagnosticsData().push_back("Adjusted setting " + fieldDiag.fieldName + ": " + fieldDiag.message);
    }

    if (loadResult.usedDefaults || hadClampedSettings)
    {
        persistUserSettings(panel, false);
    }

    panel.workflowModel().restorePerFileWorkflowStates(loaded.value().settings.perFileWorkflowStates);

    panel.refreshLibraryIndexData();
}

void RuntimeSettingsPersistence::persistUserSettings(MainPanel &panel, const bool force)
{
    const auto now = std::chrono::steady_clock::now();
    if (!force && panel.lastSettingsPersistAtState().time_since_epoch().count() > kUninitializedPersistTimestamp &&
        (now - panel.lastSettingsPersistAtState()) < kMinSettingsPersistInterval)
    {
        return;
    }

    pipeline::SettingsStore store;
    pipeline::SettingsData data;
    data.libraryFolder = panel.libraryFolderSettingData();
    data.exportFolder = panel.exportFolderSettingData();
    data.libraryFilterPresets = panel.libraryFilterPresetsData();
    data.recentFiles.clear();
    for (const auto &entry : panel.workflowModel().recentFiles())
    {
        if (!entry.path.empty())
        {
            data.recentFiles.push_back(entry.path);
        }
    }
    data.activeSourcePath = panel.workflowModel().activeSource();

    data.detection = panel.workflowModel().detectionSettings();
    data.selection = panel.workflowModel().selectionSettings();
    data.exportSettings = panel.workflowModel().exportSettings();
    data.previewGainDb = panel.workflowModel().preview().gainDb;
    data.previewMuted = panel.workflowModel().preview().muted;
    data.previewOutputDeviceId = panel.workflowModel().preview().preferredDeviceId;
    data.inputLimits = core::inputLimits();

    const auto tierState = panel.workflowModel().getTierState();
    data.detectTabTier = tierState.detectAnalyzeTier;
    data.exportTabTier = tierState.chainExportTier;

    data.perFileWorkflowStates = panel.workflowModel().perFileWorkflowStates();

    const auto saveResult = store.save(panel.appDataRoot() / kSettingsFileName, data);
    if (saveResult)
    {
        panel.setLastSettingsPersistAt(now);
        return;
    }

    core::diagnostics::write(core::diagnostics::Level::Warning, "settings",
                             "save failed error=" + std::string(core::toString(saveResult.error().code)));
}

}
