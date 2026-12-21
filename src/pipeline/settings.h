// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_H

#include <filesystem>
#include <string>
#include <vector>

#include "core/constants.h"
#include "core/input_limits.h"
#include "core/result.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_import_types.h"

namespace david303ttl::wfcTTL::pipeline {

inline constexpr size_t kMaxPerFileWorkflowStates = 50;
inline constexpr int kStaleEntryRetentionDays = 30;

struct FieldLoadDiag
{
    std::string fieldName;
    std::string message;
};

struct LoadDiagnostics
{
    std::vector<FieldLoadDiag> fields;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;

    void addClamped(const std::string& fieldName, const std::string& details);
    void addWarning(const std::string& message);
    void addError(const std::string& message);
    [[nodiscard]] std::string summary() const;
    [[nodiscard]] bool hasIssues() const noexcept;
};

struct Settings
{
    ui::DetectionSettings detection;
    ui::SelectionSettings selection;
    ui::ExportSettings exportSettings;
};

struct LibraryFilterPreset
{
    std::string name;
    std::string query;
    std::string tag;
    std::string f0Range;
    std::string centroidRange;
    std::string rmsRange;

    bool operator==(const LibraryFilterPreset &) const = default;
};

struct SettingsData
{
    bool operator==(const SettingsData &) const = default;
    std::filesystem::path libraryFolder;
    std::filesystem::path exportFolder;
    std::vector<LibraryFilterPreset> libraryFilterPresets;
    std::vector<std::filesystem::path> recentFiles;
    std::filesystem::path activeSourcePath;

    float previewGainDb{core::constants::kPreviewDefaultGainDb};
    bool previewMuted{false};
    std::string previewOutputDeviceId{core::constants::kSystemOutputDeviceId};

    core::InputLimits inputLimits;

    ui::DetectionSettings detection;

    ui::SelectionSettings selection;

    ui::ExportSettings exportSettings;

    ui::SettingsTier detectTabTier{ui::SettingsTier::Basic};

    ui::SettingsTier exportTabTier{ui::SettingsTier::Basic};

    std::vector<ui::PerFileWorkflowState> perFileWorkflowStates{};

};

struct SettingsLoadResult
{
    SettingsData settings;
    bool usedDefaults{false};
    LoadDiagnostics diagnostics;
};

class SettingsStore
{
  public:
    [[nodiscard]] core::Result<SettingsLoadResult> load(
        const std::filesystem::path& path) const;

    [[nodiscard]] core::Result<void> save(
        const std::filesystem::path& path,
        const SettingsData& settings) const;

  private:
    void validateAndClampSettings(SettingsData& settings, LoadDiagnostics& diagnostics) const;
};

}

#endif
