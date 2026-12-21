// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/runtime_settings.h"

#include <utility>

#include "core/constants.h"
#include "pipeline/settings_validator.h"

namespace david303ttl::wfcTTL::ui
{

[[nodiscard]] pipeline::Settings makePipelineSettings(const DetectionSettings &detection,
                                                      const SelectionSettings &selection,
                                                      const ExportSettings &exportSettings) noexcept
{
    pipeline::Settings settings;
    settings.detection = detection;
    settings.selection = selection;
    settings.exportSettings = exportSettings;
    return settings;
}

namespace
{

template <typename SettingsType, typename ValidatorFn>
ValidationResult runSettingsValidation(const SettingsType &settings, ValidatorFn validator) noexcept
{
    return validator(settings);
}

template <typename ValidatorFn, typename CommitFn>
bool validateAndApply(ValidatorFn &&validator, CommitFn &&commit) noexcept
{
    const auto result = validator();
    if (!result.isValid)
    {
        return false;
    }

    commit();
    return true;
}

template <typename CommitTask>
bool applyPipelineSettings(const DetectionSettings &detection, const SelectionSettings &selection,
                           const ExportSettings &exportSettings, CommitTask &&commit) noexcept
{
    return validateAndApply(
        [&]()
        { return pipeline::validate(makePipelineSettings(detection, selection, exportSettings)); },
        std::forward<CommitTask>(commit));
}

}

ValidationResult DetectionSettings::validate() const noexcept
{
    return runSettingsValidation(*this, pipeline::validateDetection);
}

detection::Config DetectionSettings::toDetectorConfig(const int sampleRate) const noexcept
{
    detection::Config config;
    config.minCycleLength = core::constants::scaleCycleLength(minCycleLength, sampleRate);
    config.maxCycleLength = core::constants::scaleCycleLength(maxCycleLength, sampleRate);
    config.zcHysteresisRatio = zcHysteresisRatio;
    config.zcMode = zcMode;
    config.cycleLengthTolerance = cycleLengthTolerance;
    config.adaptiveTolerance = adaptiveTolerance;
    config.consensusThreshold = consensusThreshold;
    config.minCycleRms = minCycleRms;
    config.maxBoundaryOffset = maxBoundaryOffset;
    config.maxCyclesModeC = maxCyclesModeC;
    config.enableSpectral = enableSpectral;
    return config;
}

DetectionSettings DetectionSettings::defaults() noexcept { return DetectionSettings{}; }

ValidationResult SelectionSettings::validate() const noexcept
{
    return runSettingsValidation(*this, pipeline::validateSelection);
}

selection::Config SelectionSettings::toSelectorConfig() const noexcept
{
    selection::Config config;
    config.strategy = strategy;
    config.targetCount = targetCount;
    config.numBins = numBins;
    config.similarityLimit = similarityLimit;
    config.balanceBy = balanceBy;
    config.seed = seed;
    config.prefilterRules = prefilterRules;
    config.unbounded = unbounded;
    return config;
}

SelectionSettings SelectionSettings::defaults() noexcept { return SelectionSettings{}; }

ValidationResult ExportSettings::validate() const noexcept
{
    return runSettingsValidation(*this, pipeline::validateExport);
}

void ExportSettings::setSampleRate(const int rate) noexcept
{
    const auto from = core::constants::exportFrameLengths(sampleRate);
    const auto to = core::constants::exportFrameLengths(rate);
    for (size_t index = 0; index < from.size(); ++index)
    {
        if (from[index] == frameLength)
        {
            frameLength = to[index];
            break;
        }
    }
    sampleRate = rate;
}

exporting::PackagingConfig
ExportSettings::toPackagerConfig(const std::filesystem::path &exportFolder,
                                 const std::string &exportId, int targetCountFromSelection) const
{
    exporting::PackagingConfig config;
    config.frameLength = frameLength;
    config.targetCount = targetCountFromSelection;
    config.chainMultiplier = core::constants::kDefaultChainMultiplier;
    config.outputRoot = exportFolder;
    config.exportId = exportId;
    config.sampleRate = sampleRate;
    config.writeTargetLengthCycles = targetLengthCycles;
    config.cycleFilenameTemplate = cycleFilenameTemplate;
    config.resamplerPolicy = resamplerPolicy;
    config.ditherMode = ditherMode;
    config.normalizationPolicy.peakTargetDbfs = core::constants::kNormalizationPeakTargetDbfs;
    config.normalizationPolicy.allowClipping = core::constants::kNormalizationAllowClipping;
    return config;
}

ExportSettings ExportSettings::defaults() noexcept { return ExportSettings{}; }

detection::Config RuntimeSettingsSnapshot::toDetectorConfig(const int sampleRate) const noexcept
{
    return detection.toDetectorConfig(sampleRate);
}

selection::Config RuntimeSettingsSnapshot::toSelectorConfig() const noexcept
{
    return selection.toSelectorConfig();
}

exporting::PackagingConfig
RuntimeSettingsSnapshot::toPackagerConfig(const std::filesystem::path &exportFolder,
                                          const std::string &exportId) const
{
    return export_.toPackagerConfig(exportFolder, exportId, selection.targetCount);
}

RuntimeSettingsSnapshot RuntimeSettings::snapshot() const noexcept
{
    RuntimeSettingsSnapshot snap;
    snap.detection = detection_;
    snap.selection = selection_;
    snap.export_ = exportSettings_;

    return snap;
}

void RuntimeSettings::restoreFromSnapshot(const RuntimeSettingsSnapshot &snapshot) noexcept
{
    detection_ = snapshot.detection;
    selection_ = snapshot.selection;
    exportSettings_ = snapshot.export_;
}

const DetectionSettings &RuntimeSettings::detection() const noexcept { return detection_; }

bool RuntimeSettings::setDetectionSettings(const DetectionSettings &settings) noexcept
{
    return applyPipelineSettings(settings, selection_, exportSettings_,
                                 [&]() { detection_ = settings; });
}

const SelectionSettings &RuntimeSettings::selection() const noexcept { return selection_; }

bool RuntimeSettings::setSelectionSettings(const SelectionSettings &settings) noexcept
{
    return applyPipelineSettings(detection_, settings, exportSettings_,
                                 [&]() { selection_ = settings; });
}

const ExportSettings &RuntimeSettings::exportSettings() const noexcept { return exportSettings_; }

bool RuntimeSettings::setExportSettings(const ExportSettings &settings) noexcept
{
    return applyPipelineSettings(detection_, selection_, settings,
                                 [&]() { exportSettings_ = settings; });
}

bool RuntimeSettings::setPipelineSettings(const DetectionSettings &detection,
                                          const SelectionSettings &selection,
                                          const ExportSettings &exportSettings) noexcept
{
    return applyPipelineSettings(detection, selection, exportSettings,
                                 [&]()
                                 {
                                     detection_ = detection;
                                     selection_ = selection;
                                     exportSettings_ = exportSettings;
                                 });
}

ValidationResult RuntimeSettings::validate() const noexcept
{
    return pipeline::validate(makePipelineSettings(detection_, selection_, exportSettings_));
}

void RuntimeSettings::resetToDefaults() noexcept
{
    detection_ = DetectionSettings::defaults();
    selection_ = SelectionSettings::defaults();
    exportSettings_ = ExportSettings::defaults();
}

}
