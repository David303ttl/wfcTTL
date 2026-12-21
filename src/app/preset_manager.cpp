// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "app/preset_manager.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "core/constants.h"
#include "core/diagnostic_log.h"
#include "core/storage_utils.h"
#include "core/string_utils.h"
#include "pipeline/settings.h"
#include "pipeline/settings/settings_codec.h"
#include "pipeline/settings_validator.h"

namespace david303ttl::wfcTTL::app {
namespace {
constexpr char kUserPresetPrefix[] = "user.";
constexpr char kPresetExtension[] = ".json";
constexpr float kLibraryConsensusThreshold = 0.75f;
constexpr float kLibraryMinCycleRms = 0.005f;
constexpr int kLibrarySeed = 12345;
constexpr int kFastPresetMaxCyclesModeC = 4000;
constexpr float kRelaxedConsensusThreshold = 0.25f;
constexpr float kRelaxedCycleLengthTolerance = 0.40f;
constexpr float kRelaxedMinCycleRms = 1.0e-6f;
constexpr float kRelaxedZcHysteresisRatio = 0.05f;
constexpr float kLibrarySimilarityLimit = 0.8f;
constexpr float kRelaxedSimilarityLimit = 0.97f;

[[nodiscard]] ui::DetectionSettings detectionAnalysis()
{
    return ui::DetectionSettings::defaults();
}

[[nodiscard]] ui::SelectionSettings selectionAnalysis()
{
    auto s = ui::SelectionSettings::defaults();
    s.targetCount = core::constants::kUiDefaultTargetFrameCount;
    return s;
}

[[nodiscard]] ui::ExportSettings exportAnalysis()
{
    auto e = ui::ExportSettings::defaults();
    e.frameLength = core::constants::kDigitaktFrameLenC3;
    return e;
}

[[nodiscard]] std::optional<std::string> userPresetStem(const std::string &presetId)
{
    if (presetId.rfind(kUserPresetPrefix, 0) != 0 || presetId.size() == std::string_view(kUserPresetPrefix).size())
    {
        return std::nullopt;
    }
    return presetId.substr(std::string_view(kUserPresetPrefix).size());
}

[[nodiscard]] bool isBlank(const std::string &text)
{
    return std::all_of(text.begin(), text.end(), [](const unsigned char ch) { return std::isspace(ch) != 0; });
}

}

PresetManager::PresetManager(std::filesystem::path root) : root_(std::move(root)) {}

std::vector<DetectionPresetRecord> PresetManager::builtInDetectionPresets()
{
    std::vector<DetectionPresetRecord> records;

    DetectionPresetRecord analysis;
    analysis.id = "builtin.analysis";
    analysis.name = "Analysis";
    analysis.builtIn = true;
    analysis.detection = detectionAnalysis();
    analysis.selection = selectionAnalysis();
    analysis.exportSettings = exportAnalysis();
    records.push_back(analysis);

    DetectionPresetRecord library = analysis;
    library.id = "builtin.scw_library";
    library.name = "SCW Library";
    library.detection.mode = detection::Mode::ScwLibrary;
    library.detection.consensusThreshold = kLibraryConsensusThreshold;
    library.detection.minCycleRms = kLibraryMinCycleRms;
    library.selection.strategy = selection::Strategy::ThresholdUnique;
    library.selection.similarityLimit = kLibrarySimilarityLimit;
    library.selection.seed = kLibrarySeed;
    library.exportSettings.ditherMode = exporting::DitherMode::Tpdf;
    records.push_back(library);

    DetectionPresetRecord allScw = analysis;
    allScw.id = "builtin.all_scw";
    allScw.name = "All SCW";
    allScw.detection.mode = detection::Mode::AllScw;
    records.push_back(allScw);

    DetectionPresetRecord fast = analysis;
    fast.id = "builtin.fast";
    fast.name = "Fast";
    fast.detection.mode = detection::Mode::Analysis;
    fast.detection.enableSpectral = false;
    fast.detection.maxCyclesModeC = kFastPresetMaxCyclesModeC;
    fast.selection.strategy = selection::Strategy::MaxMin;
    fast.exportSettings.resamplerPolicy = exporting::ResamplerPolicy::LinearFallback;
    fast.exportSettings.ditherMode = exporting::DitherMode::None;
    records.push_back(fast);

    DetectionPresetRecord relaxed = analysis;
    relaxed.id = "builtin.relaxed";
    relaxed.name = "Relaxed";
    relaxed.detection.consensusThreshold = kRelaxedConsensusThreshold;
    relaxed.detection.cycleLengthTolerance = kRelaxedCycleLengthTolerance;
    relaxed.detection.minCycleRms = kRelaxedMinCycleRms;
    relaxed.detection.adaptiveTolerance = true;
    relaxed.detection.zcHysteresisRatio = kRelaxedZcHysteresisRatio;
    relaxed.selection.similarityLimit = kRelaxedSimilarityLimit;
    records.push_back(relaxed);

    return records;
}

std::vector<DetectionPresetRecord> PresetManager::listDetectionPresets() const
{
    auto records = builtInDetectionPresets();
    const auto root = root_;
    std::error_code ec;
    if (!std::filesystem::exists(root, ec) || ec)
    {
        return records;
    }

    for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto &entry = *it;
        std::error_code statusError;
        if (!entry.is_regular_file(statusError))
        {
            continue;
        }
        const auto path = entry.path();
        if (path.extension() != kPresetExtension)
        {
            continue;
        }
        std::string reason;
        const auto text = core::storage::readUtf8Text(path, core::ErrorCode::StorageCommitFailed);
        auto preset = text ? pipeline::settings::readPreset(text.value(), reason) : std::nullopt;
        if (!text)
        {
            reason = text.error().message;
        }
        else if (preset.has_value())
        {
            if (const auto validation = pipeline::validate(*preset); !validation.isValid)
            {
                reason = validation.summary();
                preset.reset();
            }
        }
        if (!preset.has_value())
        {
            core::diagnostics::write(core::diagnostics::Level::Warning, "preset",
                                     "rejected file=" + core::diagnostics::pathLabel(path) + " reason=" + reason);
            continue;
        }
        const auto stemUtf8 = core::storage::pathToUtf8(path.stem());
        DetectionPresetRecord record;
        record.id = std::string(kUserPresetPrefix) + stemUtf8;
        record.name = stemUtf8;
        record.builtIn = false;
        record.detection = preset->detection;
        record.selection = preset->selection;
        record.exportSettings = preset->exportSettings;
        records.push_back(std::move(record));
    }
    return records;
}

std::optional<DetectionPresetRecord> PresetManager::findDetectionPreset(const std::string &presetId) const
{
    const auto presets = listDetectionPresets();
    const auto it = std::find_if(presets.begin(), presets.end(), [&presetId](const DetectionPresetRecord &record) {
        return record.id == presetId;
    });
    if (it == presets.end())
    {
        return std::nullopt;
    }
    return *it;
}

std::optional<std::string> PresetManager::saveDetectionPreset(const std::string &name,
                                                              const ui::DetectionSettings &detection,
                                                              const ui::SelectionSettings &selection,
                                                              const ui::ExportSettings &exportSettings) const
{
    if (presetNameError(name, true).has_value())
    {
        return std::nullopt;
    }

    const auto root = root_;
    if (!core::storage::ensureDirectory(root, core::ErrorCode::StorageCommitFailed))
    {
        return std::nullopt;
    }

    const auto path = userPresetPath(name);
    if (!path || !core::storage::writeUtf8Atomically(*path,
                                                pipeline::settings::writePreset({detection, selection, exportSettings}),
                                                core::ErrorCode::StorageCommitFailed))
    {
        return std::nullopt;
    }
    return std::string(kUserPresetPrefix) + name;
}

bool PresetManager::deleteDetectionPreset(const std::string &presetId) const
{
    const auto stem = userPresetStem(presetId);
    std::error_code ec;
    const auto path = stem.has_value() ? userPresetPath(*stem) : std::nullopt;
    return path.has_value() && std::filesystem::remove(*path, ec) && !ec;
}

std::optional<std::filesystem::path> PresetManager::userPresetPath(const std::string &name) const
{
    auto path = core::storage::joinName(root_, name + kPresetExtension, core::ErrorCode::InvalidArgument);
    if (!path)
    {
        return std::nullopt;
    }
    return std::move(path.value());
}

std::optional<std::string> PresetManager::presetNameError(const std::string &name, const bool allowOverwrite) const
{
    if (isBlank(name))
    {
        return "Preset name is required";
    }
    for (const auto &builtIn : builtInDetectionPresets())
    {
        if (core::toLowerAscii(builtIn.name) == core::toLowerAscii(name))
        {
            return "\"" + builtIn.name + "\" is a built-in preset name";
        }
    }
    const auto path = userPresetPath(name);
    if (!path)
    {
        return "\"" + name + "\" is not a valid file name";
    }
    std::error_code ec;
    if (!allowOverwrite && std::filesystem::exists(*path, ec))
    {
        return "A preset named \"" + name + "\" already exists";
    }
    return std::nullopt;
}

std::optional<std::string> PresetManager::duplicateDetectionPreset(const std::string &presetId,
                                                                   const std::string &newName) const
{
    const auto source = findDetectionPreset(presetId);
    if (!source.has_value() || presetNameError(newName, false).has_value())
    {
        return std::nullopt;
    }
    return saveDetectionPreset(newName, source->detection, source->selection, source->exportSettings);
}

std::optional<std::string> PresetManager::renameDetectionPreset(const std::string &presetId,
                                                                const std::string &newName) const
{
    const auto oldStem = userPresetStem(presetId);
    const auto oldPath = oldStem.has_value() ? userPresetPath(*oldStem) : std::nullopt;
    const auto newPath = userPresetPath(newName);
    if (!oldPath || !newPath)
    {
        return std::nullopt;
    }
    std::error_code ec;
    const bool sameFile = std::filesystem::equivalent(*oldPath, *newPath, ec);
    if (presetNameError(newName, sameFile).has_value())
    {
        return std::nullopt;
    }
    std::filesystem::rename(*oldPath, *newPath, ec);
    if (ec)
    {
        return std::nullopt;
    }
    return std::string(kUserPresetPrefix) + newName;
}

bool PresetManager::matchesDetectionPreset(const DetectionPresetRecord &record,
                                           const ui::DetectionSettings &detection,
                                           const ui::SelectionSettings &selection,
                                           const ui::ExportSettings &exportSettings)
{
    auto presetSelection = record.selection;
    presetSelection.targetCount = selection.targetCount;
    auto presetExport = record.exportSettings;
    presetExport.setSampleRate(exportSettings.sampleRate);
    return record.detection == detection && presetSelection == selection && presetExport == exportSettings;
}

}
