// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings/settings_codec.h"

#include <filesystem>
#include <utility>
#include <vector>

#include "core/enum_mapping.h"
#include "core/json.h"
#include "core/storage_utils.h"
#include "pipeline/settings/settings_path_utils.h"

namespace david303ttl::wfcTTL::pipeline::settings {

namespace {

namespace json = core::json;
using core::enum_mapping::StringStyle;

constexpr char kLibraryFolder[] = "library_folder";
constexpr char kExportFolder[] = "export_folder";
constexpr char kLibraryFilterPresets[] = "library_filter_presets";
constexpr char kFilterPresetName[] = "name";
constexpr char kFilterPresetQuery[] = "query";
constexpr char kFilterPresetTag[] = "tag";
constexpr char kFilterPresetF0[] = "f0_range";
constexpr char kFilterPresetCentroid[] = "centroid_range";
constexpr char kFilterPresetRms[] = "rms_range";
constexpr char kRecentFiles[] = "recent_files";
constexpr char kActiveSourcePath[] = "active_source_path";
constexpr char kPreviewGainDb[] = "preview_gain_db";
constexpr char kPreviewMuted[] = "preview_muted";
constexpr char kPreviewOutputDeviceId[] = "preview_output_device_id";

constexpr char kInputLimitsSection[] = "input_limits";
constexpr char kAudioMiB[] = "audio_mib";
constexpr char kMetadataMiB[] = "metadata_mib";

constexpr char kDetectionSection[] = "detection";
constexpr char kDetectionMode[] = "mode";
constexpr char kMinCycleLength[] = "min_cycle_length";
constexpr char kMaxCycleLength[] = "max_cycle_length";
constexpr char kCycleLengthTolerance[] = "cycle_length_tolerance";
constexpr char kZcHysteresisRatio[] = "zc_hysteresis_ratio";
constexpr char kZcMode[] = "zc_mode";
constexpr char kAdaptiveTolerance[] = "adaptive_tolerance";
constexpr char kConsensusThreshold[] = "consensus_threshold";
constexpr char kMinCycleRms[] = "min_cycle_rms";
constexpr char kMaxBoundaryOffset[] = "max_boundary_offset";
constexpr char kMaxCyclesModeC[] = "max_cycles_mode_c";
constexpr char kEnableSpectral[] = "enable_spectral";

constexpr char kSelectionSection[] = "selection";
constexpr char kStrategy[] = "strategy";
constexpr char kTargetCount[] = "target_count";
constexpr char kBalanceBy[] = "balance_by";
constexpr char kNumBins[] = "num_bins";
constexpr char kSimilarityLimit[] = "similarity_limit";
constexpr char kSeed[] = "seed";
constexpr char kUnbounded[] = "unbounded";
constexpr char kChainLimit[] = "chain_limit";
constexpr char kPrefilterRulesSection[] = "prefilter_rules";
constexpr char kMinConfidence[] = "min_confidence";
constexpr char kCentroidRangeHz[] = "centroid_range_hz";
constexpr char kF0RangeHz[] = "f0_range_hz";

constexpr char kExportSection[] = "export";
constexpr char kFrameLength[] = "frame_length";
constexpr char kResamplerPolicy[] = "resampler_policy";
constexpr char kDitherMode[] = "dither_mode";
constexpr char kSampleRate[] = "sample_rate";
constexpr char kTargetLengthCycles[] = "target_length_cycles";
constexpr char kCycleFilenameTemplate[] = "cycle_filename_template";

constexpr char kPerFileWorkflowStates[] = "per_file_workflow_states";
constexpr char kSourcePath[] = "source_path";
constexpr char kRegion[] = "region";
constexpr char kUpdatedAtEpochMs[] = "updated_at_epoch_ms";

constexpr char kTierVisibilitySection[] = "tier_visibility";
constexpr char kDetectTabTier[] = "detect_tab_tier";
constexpr char kExportTabTier[] = "export_tab_tier";
constexpr char kTierBasic[] = "Basic";
constexpr char kTierAdvanced[] = "Advanced";

[[nodiscard]] juce::var pathText(const std::filesystem::path &path)
{
    return json::text(core::storage::pathToUtf8(path));
}

template <typename Enum>
[[nodiscard]] juce::var enumText(const Enum value)
{
    return json::text(core::enum_mapping::toString(value, StringStyle::SettingsPascalCase));
}

template <typename Enum, typename Parse>
[[nodiscard]] Enum readEnum(const json::Reader &reader, const char *key, Parse parse)
{
    const auto parsed = parse(reader.text(key));
    if (!parsed.has_value())
    {
        reader.fail(key, "a known setting value");
        return Enum{};
    }
    return *parsed;
}

[[nodiscard]] juce::var rangeOrNull(const std::optional<std::pair<float, float>> &range)
{
    return range.has_value() ? json::array({json::number(range->first), json::number(range->second)}) : juce::var();
}

[[nodiscard]] const char *tierText(const ui::SettingsTier tier)
{
    return tier == ui::SettingsTier::Advanced ? kTierAdvanced : kTierBasic;
}

[[nodiscard]] ui::SettingsTier readTier(const json::Reader &reader, const char *key)
{
    const auto value = reader.text(key);
    if (value != kTierBasic && value != kTierAdvanced)
    {
        reader.fail(key, "\"Basic\" or \"Advanced\"");
    }
    return value == kTierAdvanced ? ui::SettingsTier::Advanced : ui::SettingsTier::Basic;
}

[[nodiscard]] juce::var writeDetection(const ui::DetectionSettings &detection)
{
    auto object = json::makeObject();
    json::set(object, kDetectionMode, enumText(detection.mode));
    json::set(object, kMinCycleLength, detection.minCycleLength);
    json::set(object, kMaxCycleLength, detection.maxCycleLength);
    json::set(object, kCycleLengthTolerance, json::number(detection.cycleLengthTolerance));
    json::set(object, kZcHysteresisRatio, json::number(detection.zcHysteresisRatio));
    json::set(object, kZcMode, enumText(detection.zcMode));
    json::set(object, kAdaptiveTolerance, detection.adaptiveTolerance);
    json::set(object, kConsensusThreshold, json::number(detection.consensusThreshold));
    json::set(object, kMinCycleRms, json::number(detection.minCycleRms));
    json::set(object, kMaxBoundaryOffset, json::number(detection.maxBoundaryOffset));
    json::set(object, kMaxCyclesModeC, detection.maxCyclesModeC);
    json::set(object, kEnableSpectral, detection.enableSpectral);
    return object;
}

[[nodiscard]] ui::DetectionSettings readDetection(const json::Reader &reader)
{
    ui::DetectionSettings detection;
    detection.mode = readEnum<detection::Mode>(reader, kDetectionMode, core::enum_mapping::parseDetectionMode);
    detection.minCycleLength = reader.integer(kMinCycleLength);
    detection.maxCycleLength = reader.integer(kMaxCycleLength);
    detection.cycleLengthTolerance = reader.number(kCycleLengthTolerance);
    detection.zcHysteresisRatio = reader.number(kZcHysteresisRatio);
    detection.zcMode =
        readEnum<detection::ZeroCrossingMode>(reader, kZcMode, core::enum_mapping::parseZeroCrossingMode);
    detection.adaptiveTolerance = reader.boolean(kAdaptiveTolerance);
    detection.consensusThreshold = reader.number(kConsensusThreshold);
    detection.minCycleRms = reader.number(kMinCycleRms);
    detection.maxBoundaryOffset = reader.number(kMaxBoundaryOffset);
    detection.maxCyclesModeC = reader.integer(kMaxCyclesModeC);
    detection.enableSpectral = reader.boolean(kEnableSpectral);
    return detection;
}

[[nodiscard]] juce::var writeSelection(const ui::SelectionSettings &selection)
{
    auto prefilter = json::makeObject();
    const auto &rules = selection.prefilterRules;
    json::set(prefilter, kMinConfidence,
              rules.minConfidence.has_value() ? json::number(*rules.minConfidence) : juce::var());
    json::set(prefilter, kCentroidRangeHz, rangeOrNull(rules.centroidRangeHz));
    json::set(prefilter, kF0RangeHz, rangeOrNull(rules.f0RangeHz));

    auto object = json::makeObject();
    json::set(object, kStrategy, enumText(selection.strategy));
    json::set(object, kTargetCount, selection.targetCount);
    json::set(object, kBalanceBy, enumText(selection.balanceBy));
    json::set(object, kNumBins, selection.numBins);
    json::set(object, kSimilarityLimit, json::number(selection.similarityLimit));
    json::set(object, kSeed, selection.seed);
    json::set(object, kUnbounded, selection.unbounded);
    json::set(object, kChainLimit, selection.chainLimit);
    json::set(object, kPrefilterRulesSection, prefilter);
    return object;
}

[[nodiscard]] ui::SelectionSettings readSelection(const json::Reader &reader)
{
    ui::SelectionSettings selection;
    selection.strategy =
        readEnum<selection::Strategy>(reader, kStrategy, core::enum_mapping::parseSelectionStrategy);
    selection.targetCount = reader.integer(kTargetCount);
    selection.balanceBy = readEnum<selection::BalanceAxis>(reader, kBalanceBy, core::enum_mapping::parseBalanceAxis);
    selection.numBins = reader.integer(kNumBins);
    selection.similarityLimit = reader.number(kSimilarityLimit);
    selection.seed = reader.integer(kSeed);
    selection.unbounded = reader.boolean(kUnbounded);
    selection.chainLimit = reader.integer(kChainLimit);

    const auto prefilter = reader.object(kPrefilterRulesSection);
    auto &rules = selection.prefilterRules;
    rules.minConfidence = prefilter.numberOrNull(kMinConfidence);
    rules.centroidRangeHz = prefilter.rangeOrNull(kCentroidRangeHz);
    rules.f0RangeHz = prefilter.rangeOrNull(kF0RangeHz);
    return selection;
}

[[nodiscard]] juce::var writeExport(const ui::ExportSettings &exportSettings)
{
    auto object = json::makeObject();
    json::set(object, kFrameLength, exportSettings.frameLength);
    json::set(object, kResamplerPolicy, enumText(exportSettings.resamplerPolicy));
    json::set(object, kDitherMode, enumText(exportSettings.ditherMode));
    json::set(object, kSampleRate, exportSettings.sampleRate);
    json::set(object, kTargetLengthCycles, exportSettings.targetLengthCycles);
    json::set(object, kCycleFilenameTemplate, json::text(exportSettings.cycleFilenameTemplate));
    return object;
}

[[nodiscard]] ui::ExportSettings readExport(const json::Reader &reader)
{
    ui::ExportSettings exportSettings;
    exportSettings.frameLength = reader.integer(kFrameLength);
    exportSettings.resamplerPolicy =
        readEnum<exporting::ResamplerPolicy>(reader, kResamplerPolicy, core::enum_mapping::parseResamplerPolicy);
    exportSettings.ditherMode =
        readEnum<exporting::DitherMode>(reader, kDitherMode, core::enum_mapping::parseDitherMode);
    exportSettings.sampleRate = reader.integer(kSampleRate);
    exportSettings.targetLengthCycles = reader.boolean(kTargetLengthCycles);
    exportSettings.cycleFilenameTemplate = reader.text(kCycleFilenameTemplate);
    return exportSettings;
}

[[nodiscard]] juce::var writeFilterPresets(const std::vector<LibraryFilterPreset> &presets)
{
    std::vector<juce::var> items;
    for (const auto &preset : presets)
    {
        auto object = json::makeObject();
        json::set(object, kFilterPresetName, json::text(preset.name));
        json::set(object, kFilterPresetQuery, json::text(preset.query));
        json::set(object, kFilterPresetTag, json::text(preset.tag));
        json::set(object, kFilterPresetF0, json::text(preset.f0Range));
        json::set(object, kFilterPresetCentroid, json::text(preset.centroidRange));
        json::set(object, kFilterPresetRms, json::text(preset.rmsRange));
        items.push_back(std::move(object));
    }
    return json::array(std::move(items));
}

void readFilterPresets(const json::Reader &reader, SettingsData &settings, LoadDiagnostics &diagnostics)
{
    for (const auto &item : reader.objects(kLibraryFilterPresets))
    {
        LibraryFilterPreset preset{item.text(kFilterPresetName),   item.text(kFilterPresetQuery),
                                   item.text(kFilterPresetTag),    item.text(kFilterPresetF0),
                                   item.text(kFilterPresetCentroid), item.text(kFilterPresetRms)};
        if (preset.name.empty())
        {
            diagnostics.addWarning("Library filter preset without a name was dropped");
            continue;
        }
        settings.libraryFilterPresets.push_back(std::move(preset));
    }
}

[[nodiscard]] juce::var writePerFileStates(const std::vector<ui::PerFileWorkflowState> &states)
{
    std::vector<juce::var> items;
    for (const auto &state : states)
    {
        if (state.sourcePath.empty())
        {
            continue;
        }
        auto region = state.region;
        region.validateAndApplyDefaults();

        auto object = json::makeObject();
        json::set(object, kSourcePath, pathText(state.sourcePath));
        json::set(object, kRegion, region.toVar());
        json::set(object, kUpdatedAtEpochMs, static_cast<juce::int64>(state.updatedAtEpochMs));
        items.push_back(std::move(object));
    }
    return json::array(std::move(items));
}

void readPerFileStates(const json::Reader &reader, SettingsData &settings, LoadDiagnostics &diagnostics)
{
    for (const auto &item : reader.objects(kPerFileWorkflowStates))
    {
        ui::PerFileWorkflowState state;
        state.sourcePath = normalizePersistedPath(core::storage::pathFromUtf8(item.text(kSourcePath)));
        state.region = ui::WorkingRegionSnapshot::read(item.object(kRegion));
        state.updatedAtEpochMs = item.integer64(kUpdatedAtEpochMs);
        if (state.sourcePath.empty())
        {
            diagnostics.addWarning("Per-file workflow state with an unusable source path was dropped");
            continue;
        }
        std::error_code existsError;
        state.available = std::filesystem::exists(state.sourcePath, existsError) && !existsError;
        settings.perFileWorkflowStates.push_back(std::move(state));
    }
}

void readFolder(const json::Reader &reader, const char *key, std::filesystem::path &target,
                LoadDiagnostics &diagnostics)
{
    const auto folder = reader.text(key);
    if (folder.empty())
    {
        return;
    }
    target = sanitizeFolderPath(core::storage::pathFromUtf8(folder));
    if (target.empty())
    {
        diagnostics.addWarning(std::string("Ignored ") + key + ": not an absolute folder path; choose it again");
    }
}

void readInputLimits(const json::Reader &reader, core::InputLimits &limits, LoadDiagnostics &diagnostics)
{
    limits.audioMiB = reader.integer(kAudioMiB);
    limits.metadataMiB = reader.integer(kMetadataMiB);
    if (reader.failed())
    {
        return;
    }
    if (!core::InputLimits::isAudioChoice(limits.audioMiB))
    {
        diagnostics.addClamped("input_limits.audio_mib", "not an offered size; using the default");
        limits.audioMiB = core::InputLimits::kDefaultAudioMiB;
    }
    if (!core::InputLimits::isMetadataChoice(limits.metadataMiB))
    {
        diagnostics.addClamped("input_limits.metadata_mib", "not an offered size; using the default");
        limits.metadataMiB = core::InputLimits::kDefaultMetadataMiB;
    }
}

}

std::string writeSettings(const SettingsData &settings)
{
    std::vector<juce::var> recentFiles;
    for (const auto &path : settings.recentFiles)
    {
        recentFiles.push_back(pathText(path));
    }

    auto inputLimits = json::makeObject();
    json::set(inputLimits, kAudioMiB, settings.inputLimits.audioMiB);
    json::set(inputLimits, kMetadataMiB, settings.inputLimits.metadataMiB);

    auto tiers = json::makeObject();
    json::set(tiers, kDetectTabTier, json::text(tierText(settings.detectTabTier)));
    json::set(tiers, kExportTabTier, json::text(tierText(settings.exportTabTier)));

    auto root = json::makeObject();
    json::set(root, kLibraryFolder, pathText(settings.libraryFolder));
    json::set(root, kExportFolder, pathText(settings.exportFolder));
    json::set(root, kLibraryFilterPresets, writeFilterPresets(settings.libraryFilterPresets));
    json::set(root, kRecentFiles, json::array(std::move(recentFiles)));
    json::set(root, kActiveSourcePath, pathText(settings.activeSourcePath));
    json::set(root, kPreviewGainDb, json::number(settings.previewGainDb));
    json::set(root, kPreviewMuted, settings.previewMuted);
    json::set(root, kPreviewOutputDeviceId, json::text(settings.previewOutputDeviceId));
    json::set(root, kInputLimitsSection, inputLimits);
    json::set(root, kDetectionSection, writeDetection(settings.detection));
    json::set(root, kSelectionSection, writeSelection(settings.selection));
    json::set(root, kExportSection, writeExport(settings.exportSettings));
    json::set(root, kPerFileWorkflowStates, writePerFileStates(settings.perFileWorkflowStates));
    json::set(root, kTierVisibilitySection, tiers);
    return json::writeDocument(root);
}

std::string writePreset(const Settings &preset)
{
    auto root = json::makeObject();
    json::set(root, kDetectionSection, writeDetection(preset.detection));
    json::set(root, kSelectionSection, writeSelection(preset.selection));
    json::set(root, kExportSection, writeExport(preset.exportSettings));
    return json::writeDocument(root);
}

std::optional<Settings> readPreset(const std::string_view text, std::string &error)
{
    const auto document = json::parseDocument(text);
    if (!document)
    {
        error = document.error().message;
        return std::nullopt;
    }
    const json::Reader reader(document.value());
    Settings preset{readDetection(reader.object(kDetectionSection)), readSelection(reader.object(kSelectionSection)),
                    readExport(reader.object(kExportSection))};
    if (reader.failed())
    {
        error = reader.error();
        return std::nullopt;
    }
    return preset;
}

std::optional<SettingsData> readSettings(const std::string_view text, LoadDiagnostics &diagnostics)
{
    const auto document = json::parseDocument(text);
    if (!document)
    {
        diagnostics.addError(document.error().message);
        return std::nullopt;
    }

    const json::Reader reader(document.value());
    LoadDiagnostics adjustments;
    SettingsData settings;
    readFolder(reader, kLibraryFolder, settings.libraryFolder, adjustments);
    readFolder(reader, kExportFolder, settings.exportFolder, adjustments);
    readFilterPresets(reader, settings, adjustments);
    for (const auto &recent : reader.texts(kRecentFiles))
    {
        if (auto path = normalizePersistedPath(core::storage::pathFromUtf8(recent)); !path.empty())
        {
            settings.recentFiles.push_back(std::move(path));
        }
    }
    settings.activeSourcePath = normalizePersistedPath(core::storage::pathFromUtf8(reader.text(kActiveSourcePath)));
    settings.previewGainDb = reader.number(kPreviewGainDb);
    settings.previewMuted = reader.boolean(kPreviewMuted);
    settings.previewOutputDeviceId = reader.text(kPreviewOutputDeviceId);
    readInputLimits(reader.object(kInputLimitsSection), settings.inputLimits, adjustments);
    settings.detection = readDetection(reader.object(kDetectionSection));
    settings.selection = readSelection(reader.object(kSelectionSection));
    settings.exportSettings = readExport(reader.object(kExportSection));
    readPerFileStates(reader, settings, adjustments);
    const auto tiers = reader.object(kTierVisibilitySection);
    settings.detectTabTier = readTier(tiers, kDetectTabTier);
    settings.exportTabTier = readTier(tiers, kExportTabTier);

    if (reader.failed())
    {
        diagnostics.addError("Settings file rejected: " + reader.error());
        return std::nullopt;
    }
    diagnostics.fields.insert(diagnostics.fields.end(), adjustments.fields.begin(), adjustments.fields.end());
    diagnostics.warnings.insert(diagnostics.warnings.end(), adjustments.warnings.begin(), adjustments.warnings.end());
    return settings;
}

}
