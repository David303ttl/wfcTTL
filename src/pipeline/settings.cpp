// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings.h"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <utility>

#include "core/error.h"
#include "core/storage_utils.h"
#include "pipeline/settings/settings_codec.h"
#include "pipeline/settings/validators/detection_validator.h"
#include "pipeline/settings/validators/export_validator.h"
#include "pipeline/settings/validators/selection_validator.h"

namespace david303ttl::wfcTTL::pipeline {

void LoadDiagnostics::addClamped(const std::string& fieldName, const std::string& details)
{
    fields.push_back(FieldLoadDiag{fieldName, details});
}

void LoadDiagnostics::addWarning(const std::string& message)
{
    warnings.push_back(message);
}

void LoadDiagnostics::addError(const std::string& message)
{
    errors.push_back(message);
}

std::string LoadDiagnostics::summary() const
{
    std::ostringstream oss;
    oss << fields.size() << " settings adjusted";
    if (!warnings.empty())
    {
        oss << ", " << warnings.size() << " warnings";
    }
    if (!errors.empty())
    {
        oss << ", " << errors.size() << " errors";
    }
    return oss.str();
}

bool LoadDiagnostics::hasIssues() const noexcept
{
    return !warnings.empty() || !errors.empty();
}

namespace {

constexpr int64_t kMinUpdatedAtEpochMs = 0;
}

core::Result<SettingsLoadResult> SettingsStore::load(
    const std::filesystem::path& path) const
{
    SettingsLoadResult result;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec)
    {
        result.usedDefaults = true;
        result.diagnostics.addWarning("Settings file missing; runtime defaults are active.");
        return result;
    }

    const auto read = core::storage::readUtf8Text(path, core::ErrorCode::StorageCommitFailed);
    if (!read)
    {
        result.usedDefaults = true;
        result.diagnostics.addError("Failed to read settings file; runtime defaults are active.");
        return result;
    }

    auto settings = settings::readSettings(read.value(), result.diagnostics);
    if (!settings.has_value())
    {
        result.usedDefaults = true;
        return result;
    }
    result.settings = std::move(*settings);
    validateAndClampSettings(result.settings, result.diagnostics);
    return result;
}

core::Result<void> SettingsStore::save(
    const std::filesystem::path& path,
    const SettingsData& settings) const
{
    if (!path.has_parent_path())
    {
        return core::makeError(core::ErrorCode::StorageCommitFailed);
    }

    const auto ensureParent =
        core::storage::ensureDirectory(path.parent_path(), core::ErrorCode::StorageCommitFailed);
    if (!ensureParent)
    {
        return ensureParent.error();
    }

    return core::storage::writeUtf8Atomically(path, settings::writeSettings(settings),
                                              core::ErrorCode::StorageCommitFailed);
}

void SettingsStore::validateAndClampSettings(
    SettingsData& settings,
    LoadDiagnostics& diag) const
{
    settings::validators::DetectionValidator detectionValidator;
    settings::validators::SelectionValidator selectionValidator;
    settings::validators::ExportValidator exportValidator;

    static_cast<void>(detectionValidator.clampToValid(settings.detection, diag));
    static_cast<void>(selectionValidator.clampToValid(settings.selection, diag));
    static_cast<void>(exportValidator.clampToValid(settings.exportSettings, diag));

    auto &normalizedStates = settings.perFileWorkflowStates;
    for (auto &state : normalizedStates)
    {
        if (state.updatedAtEpochMs < kMinUpdatedAtEpochMs)
        {
            state.updatedAtEpochMs = kMinUpdatedAtEpochMs;
            diag.addClamped(
                "per_file_workflow_states[].updated_at_epoch_ms",
                "clamped negative timestamp to " + std::to_string(kMinUpdatedAtEpochMs));
        }
    }

    std::sort(normalizedStates.begin(), normalizedStates.end(), [](const ui::PerFileWorkflowState& a,
                                                                   const ui::PerFileWorkflowState& b) {
        if (a.updatedAtEpochMs != b.updatedAtEpochMs)
        {
            return a.updatedAtEpochMs > b.updatedAtEpochMs;
        }
        return a.sourcePath < b.sourcePath;
    });
    if (normalizedStates.size() > kMaxPerFileWorkflowStates)
    {
        diag.addWarning("Truncated per-file workflow state cache to " +
                        std::to_string(kMaxPerFileWorkflowStates) + " entries.");
        normalizedStates.resize(kMaxPerFileWorkflowStates);
    }
}
}

