// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_APP_PRESET_MANAGER_H
#define DAVID303TTL_WFCTTL_APP_PRESET_MANAGER_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::app {

struct DetectionPresetRecord
{
    std::string id;
    std::string name;
    bool builtIn{false};
    ui::DetectionSettings detection;
    ui::SelectionSettings selection;
    ui::ExportSettings exportSettings;
};

class PresetManager
{
  public:
    explicit PresetManager(std::filesystem::path root);

    [[nodiscard]] std::vector<DetectionPresetRecord> listDetectionPresets() const;
    [[nodiscard]] std::optional<DetectionPresetRecord> findDetectionPreset(const std::string &presetId) const;
    [[nodiscard]] std::optional<std::string> saveDetectionPreset(const std::string &name,
                                                                 const ui::DetectionSettings &detection,
                                                                 const ui::SelectionSettings &selection,
                                                                 const ui::ExportSettings &exportSettings) const;
    [[nodiscard]] bool deleteDetectionPreset(const std::string &presetId) const;
    [[nodiscard]] std::optional<std::string> duplicateDetectionPreset(const std::string &presetId,
                                                                      const std::string &newName) const;
    [[nodiscard]] std::optional<std::string> renameDetectionPreset(const std::string &presetId,
                                                                   const std::string &newName) const;
    [[nodiscard]] std::optional<std::string> presetNameError(const std::string &name, bool allowOverwrite) const;
    [[nodiscard]] static bool matchesDetectionPreset(const DetectionPresetRecord &record,
                                                     const ui::DetectionSettings &detection,
                                                     const ui::SelectionSettings &selection,
                                                     const ui::ExportSettings &exportSettings);

  private:
    [[nodiscard]] static std::vector<DetectionPresetRecord> builtInDetectionPresets();
    [[nodiscard]] std::optional<std::filesystem::path> userPresetPath(const std::string &name) const;

    std::filesystem::path root_;
};

}

#endif
