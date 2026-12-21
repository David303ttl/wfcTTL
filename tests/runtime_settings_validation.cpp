// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <filesystem>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include "pipeline/settings/validators/detection_validator.h"
#include "pipeline/settings/validators/export_validator.h"
#include "pipeline/settings/validators/selection_validator.h"
#include "pipeline/settings_validator.h"
#include "ui/runtime_settings.h"
#include "ui/settings_text_codec.h"

namespace ui = david303ttl::wfcTTL::ui;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace core = david303ttl::wfcTTL::core;
namespace validators = david303ttl::wfcTTL::pipeline::settings::validators;

static_assert(std::is_same_v<ui::ValidationResult, pipeline::ValidationResult>);

namespace {
constexpr int kCrossFieldDetectionMinCycleLength = 2048;
constexpr int kCrossFieldDetectionMaxCycleLength = 1024;
constexpr int kInvalidDetectionMaxCycleLength = core::constants::kDetectionMaxCycleLengthMax + 1;
constexpr int kInvalidDetectionMaxCyclesModeC = core::constants::kDetectionMaxCyclesModeCMin - 1;
constexpr int kSelectionValidationTargetCount = 4;
constexpr int kSelectionValidationNumBins = 8;
constexpr int kSelectionUnclampedTargetCount = 5000;
constexpr float kPrefilterCentroidHighHz = 1200.0f;
constexpr float kPrefilterCentroidLowHz = 600.0f;
constexpr int kExportFrameLengthValidation = 4000;
constexpr int kInvalidExportFrameLength = 400;
constexpr int kUnsupportedExportSampleRate = 96000;
constexpr int kExpectedExportErrorCount = 2;
constexpr int kConversionDetectionMinCycleLength = 128;
constexpr int kConversionDetectionMaxCycleLength = 4096;
constexpr int kConversionDetectionMaxCyclesModeC = 321;
constexpr int kConversionSampleRate44k1 = 44100;
constexpr int kSelectionConversionTargetCount = 32;
constexpr int kSelectionConversionNumBins = 5;
constexpr int kSelectionConversionExportFrameLength = 512;
constexpr int kSelectionConversionSeed = 42;
constexpr float kSelectionConversionPrefilterCentroidMaxHz = 5000.0f;
constexpr float kSelectionConversionPrefilterF0MinHz = 80.0f;
constexpr float kSelectionConversionPrefilterF0MaxHz = 400.0f;
constexpr int kSelectionConversionPackagingTargetCount = 99;
constexpr int kRuntimeDetectionMinCycleLength = 128;
constexpr int kRuntimeDetectionMaxCycleLength = 512;
constexpr int kRuntimeDetectionFallbackMinCycleLength = 256;
constexpr int kRuntimeSelectionTargetCount = 10;
constexpr int kRuntimeSelectionValidationNumBins = 4;
constexpr int kRuntimeSelectionInvalidTargetCount = 20;
constexpr int kRuntimeExportResetFrameLength = 1024;

[[nodiscard]] bool containsFieldMessage(const std::vector<std::string> &messages, const std::string &field)
{
    const std::string needle = "[" + field + "]";
    for (const auto &message : messages)
    {
        if (message.find(needle) != std::string::npos)
        {
            return true;
        }
    }
    return false;
}
}

TEST_CASE("Settings validation", "[ui][pipeline][settings][validation][validators]")
{
    SECTION("Detection settings reject reversed and out-of-range values and clamp them on load")
    {
        auto crossField = ui::DetectionSettings::defaults();
        crossField.minCycleLength = kCrossFieldDetectionMinCycleLength;
        crossField.maxCycleLength = kCrossFieldDetectionMaxCycleLength;
        const auto crossFieldResult = crossField.validate();
        REQUIRE_FALSE(crossFieldResult.isValid);
        REQUIRE(crossFieldResult.errors.size() == 1);
        REQUIRE(containsFieldMessage(crossFieldResult.errors, "maxCycleLength"));

        auto settings = ui::DetectionSettings::defaults();
        settings.minCycleLength = 1;
        settings.maxCycleLength = kInvalidDetectionMaxCycleLength;
        settings.cycleLengthTolerance = -0.1f;
        settings.zcHysteresisRatio = 0.9f;
        settings.consensusThreshold = 1.2f;
        settings.minCycleRms = -0.2f;
        settings.maxBoundaryOffset = 2.0f;
        settings.maxCyclesModeC = kInvalidDetectionMaxCyclesModeC;
        validators::DetectionValidator validator;
        const auto validation = validator.validate(settings);
        REQUIRE_FALSE(validation.isValid);
        for (const auto *field : {"minCycleLength", "maxCycleLength", "cycleLengthTolerance", "zcHysteresisRatio",
                                  "consensusThreshold", "minCycleRms", "maxBoundaryOffset", "maxCyclesModeC"})
        {
            INFO(field);
            REQUIRE(containsFieldMessage(validation.errors, field));
        }

        pipeline::LoadDiagnostics diagnostics;
        REQUIRE(validator.clampToValid(settings, diagnostics));
        REQUIRE(settings.minCycleLength == core::constants::kDetectionMinCycleLengthMin);
        REQUIRE(settings.maxCycleLength == core::constants::kDetectionMaxCycleLengthMax);
        REQUIRE(settings.cycleLengthTolerance == Approx(core::constants::kDetectionCycleLengthToleranceMin));
        REQUIRE(settings.zcHysteresisRatio == Approx(core::constants::kDetectionZcHysteresisRatioMax));
        REQUIRE(settings.consensusThreshold == Approx(core::constants::kDetectionConsensusThresholdMax));
        REQUIRE(settings.minCycleRms == Approx(core::constants::kDetectionMinCycleRmsMin));
        REQUIRE(settings.maxBoundaryOffset == Approx(core::constants::kDetectionMaxBoundaryOffsetMax));
        REQUIRE(settings.maxCyclesModeC == core::constants::kDetectionMaxCyclesModeCMin);

        settings.cycleLengthTolerance = std::numeric_limits<float>::quiet_NaN();
        REQUIRE_FALSE(validator.validate(settings).isValid);
        REQUIRE(validator.clampToValid(settings, diagnostics));
        REQUIRE(settings.cycleLengthTolerance == Approx(core::constants::kDetectionCycleLengthToleranceMin));
    }

    SECTION("Selection settings reject out-of-range values, keep large targets and clamp on load")
    {
        auto crossField = ui::SelectionSettings::defaults();
        crossField.targetCount = kSelectionValidationTargetCount;
        crossField.numBins = kSelectionValidationNumBins;
        const auto crossFieldResult = crossField.validate();
        REQUIRE(crossFieldResult.isValid);
        REQUIRE(crossFieldResult.errors.empty());
        REQUIRE(containsFieldMessage(crossFieldResult.info, "numBins"));

        validators::SelectionValidator validator;
        pipeline::LoadDiagnostics diagnostics;
        auto large = ui::SelectionSettings::defaults();
        large.targetCount = kSelectionUnclampedTargetCount;
        REQUIRE_FALSE(validator.clampToValid(large, diagnostics));
        REQUIRE(large.targetCount == kSelectionUnclampedTargetCount);
        large.chainLimit = core::constants::kSelectionChainMultiplierMax + 1;
        REQUIRE(validator.clampToValid(large, diagnostics));
        REQUIRE(large.chainLimit == core::constants::kSelectionChainMultiplierMax);
        large.targetCount = core::constants::kSelectionTargetCountMax + 1;
        REQUIRE(validator.clampToValid(large, diagnostics));
        REQUIRE(large.targetCount == core::constants::kSelectionTargetCountMax);

        auto settings = ui::SelectionSettings::defaults();
        settings.targetCount = 0;
        settings.numBins = 0;
        settings.similarityLimit = 2.0f;
        settings.prefilterRules.minConfidence = 1.5f;
        const auto validation = validator.validate(settings);
        REQUIRE_FALSE(validation.isValid);
        REQUIRE(containsFieldMessage(validation.errors, "targetCount"));
        REQUIRE(containsFieldMessage(validation.errors, "numBins"));
        REQUIRE(containsFieldMessage(validation.errors, "similarityLimit"));
        REQUIRE(validator.clampToValid(settings, diagnostics));
        REQUIRE(settings.targetCount == core::constants::kSelectionTargetCountMin);
        REQUIRE(settings.numBins == core::constants::kSelectionNumBinsMin);
        REQUIRE(settings.similarityLimit == Approx(core::constants::kSelectionSimilarityLimitMax));
        REQUIRE(settings.prefilterRules.minConfidence.has_value());
        REQUIRE(settings.prefilterRules.minConfidence.value() == Approx(core::constants::kSelectionRangeMax));

        settings.similarityLimit = std::numeric_limits<float>::quiet_NaN();
        settings.prefilterRules.minConfidence = std::numeric_limits<float>::quiet_NaN();
        settings.prefilterRules.centroidRangeHz = std::pair{
            std::numeric_limits<float>::quiet_NaN(), kPrefilterCentroidHighHz};
        REQUIRE_FALSE(validator.validate(settings).isValid);
        REQUIRE(validator.clampToValid(settings, diagnostics));
        REQUIRE(settings.similarityLimit == Approx(core::constants::kSelectionSimilarityLimitMin));
        REQUIRE(settings.prefilterRules.minConfidence.has_value());
        REQUIRE(settings.prefilterRules.minConfidence.value() == Approx(core::constants::kSelectionRangeMin));
        REQUIRE_FALSE(settings.prefilterRules.centroidRangeHz.has_value());
    }

    SECTION("Prefilter and export settings reject invalid ranges and results merge into one summary")
    {
        validators::SelectionValidator selectionValidator;
        auto selectionSettings = ui::SelectionSettings::defaults();
        selectionSettings.prefilterRules.centroidRangeHz =
            std::pair<float, float>{kPrefilterCentroidHighHz, kPrefilterCentroidLowHz};
        const auto prefilter = selectionValidator.validate(selectionSettings);
        REQUIRE_FALSE(prefilter.isValid);
        REQUIRE(containsFieldMessage(prefilter.errors, "selection"));

        selectionSettings.prefilterRules.centroidRangeHz =
            std::pair{-kPrefilterCentroidLowHz, kPrefilterCentroidHighHz};
        REQUIRE_FALSE(selectionValidator.validate(selectionSettings).isValid);
        pipeline::LoadDiagnostics rangeDiagnostics;
        REQUIRE(selectionValidator.clampToValid(selectionSettings, rangeDiagnostics));
        REQUIRE_FALSE(selectionSettings.prefilterRules.centroidRangeHz);
        selectionSettings.prefilterRules.minConfidence = 1.2f;
        const auto invalidConfidence = selectionValidator.validate(selectionSettings);
        REQUIRE_FALSE(invalidConfidence.isValid);
        REQUIRE(containsFieldMessage(invalidConfidence.errors, "selection"));

        auto exportSettings = ui::ExportSettings::defaults();
        exportSettings.frameLength = kInvalidExportFrameLength;
        exportSettings.sampleRate = kUnsupportedExportSampleRate;
        validators::ExportValidator validator;
        const auto exportResult = validator.validate(exportSettings);
        REQUIRE_FALSE(exportResult.isValid);
        REQUIRE(exportResult.errors.size() == kExpectedExportErrorCount);
        REQUIRE(containsFieldMessage(exportResult.errors, "sampleRate"));
        REQUIRE(containsFieldMessage(exportResult.errors, "frameLength"));
        pipeline::LoadDiagnostics diagnostics;
        REQUIRE(validator.clampToValid(exportSettings, diagnostics));
        REQUIRE(exportSettings.frameLength == ui::ExportSettings::defaults().frameLength);
        REQUIRE(exportSettings.sampleRate == core::constants::kDefaultSampleRate);

        pipeline::ValidationResult left;
        left.addError("a", "error-a");
        left.addWarning("b", "warn-b");
        left.addInfo("c", "info-c");
        pipeline::ValidationResult right;
        right.canRun = false;
        right.addError("d", "error-d");
        left.merge(right);
        const auto text = left.summary();
        REQUIRE_FALSE(left.isValid);
        REQUIRE_FALSE(left.canRun);
        REQUIRE(left.hasIssues());
        REQUIRE(left.fieldErrors.contains("a"));
        REQUIRE(left.fieldErrors.contains("d"));
        REQUIRE(text.find("Errors (2)") != std::string::npos);
        REQUIRE(text.find("Warnings (1)") != std::string::npos);
        REQUIRE(text.find("Info (1)") != std::string::npos);
    }
}

TEST_CASE("Settings conversion to engine configs", "[ui][settings][conversion]")
{
    ui::DetectionSettings detection{};
    detection.minCycleLength = kConversionDetectionMinCycleLength;
    detection.maxCycleLength = kConversionDetectionMaxCycleLength;
    detection.cycleLengthTolerance = 0.25f;
    detection.zcHysteresisRatio = 0.12f;
    detection.zcMode = david303ttl::wfcTTL::detection::ZeroCrossingMode::Neg;
    detection.adaptiveTolerance = true;
    detection.consensusThreshold = 0.77f;
    detection.minCycleRms = 0.02f;
    detection.maxBoundaryOffset = 0.44f;
    detection.maxCyclesModeC = kConversionDetectionMaxCyclesModeC;
    detection.enableSpectral = false;
    const auto detector = detection.toDetectorConfig(core::constants::kCycleLengthReferenceSampleRate);
    REQUIRE(detector.minCycleLength == kConversionDetectionMinCycleLength);
    REQUIRE(detector.maxCycleLength == kConversionDetectionMaxCycleLength);
    const auto doubled = detection.toDetectorConfig(2 * core::constants::kCycleLengthReferenceSampleRate);
    REQUIRE(doubled.minCycleLength == 2 * kConversionDetectionMinCycleLength);
    REQUIRE(doubled.maxCycleLength == 2 * kConversionDetectionMaxCycleLength);
    REQUIRE(detection.toDetectorConfig(kConversionSampleRate44k1).minCycleLength ==
            core::constants::scaleCycleLength(kConversionDetectionMinCycleLength, kConversionSampleRate44k1));
    REQUIRE(detector.cycleLengthTolerance == Approx(0.25f));
    REQUIRE(detector.zcHysteresisRatio == Approx(0.12f));
    REQUIRE(detector.zcMode == david303ttl::wfcTTL::detection::ZeroCrossingMode::Neg);
    REQUIRE(detector.adaptiveTolerance);
    REQUIRE(detector.consensusThreshold == Approx(0.77f));
    REQUIRE(detector.minCycleRms == Approx(0.02f));
    REQUIRE(detector.maxBoundaryOffset == Approx(0.44f));
    REQUIRE(detector.maxCyclesModeC == kConversionDetectionMaxCyclesModeC);
    REQUIRE_FALSE(detector.enableSpectral);

    ui::SelectionSettings selection{};
    selection.strategy = david303ttl::wfcTTL::selection::Strategy::MaxMin;
    selection.targetCount = kSelectionConversionTargetCount;
    selection.numBins = kSelectionConversionNumBins;
    selection.similarityLimit = 0.2f;
    selection.balanceBy = david303ttl::wfcTTL::selection::BalanceAxis::Hybrid;
    selection.seed = kSelectionConversionSeed;
    selection.prefilterRules.minConfidence = 0.7f;
    selection.prefilterRules.centroidRangeHz =
        std::pair<float, float>{100.0f, kSelectionConversionPrefilterCentroidMaxHz};
    selection.prefilterRules.f0RangeHz =
        std::pair<float, float>{kSelectionConversionPrefilterF0MinHz, kSelectionConversionPrefilterF0MaxHz};
    const auto selector = selection.toSelectorConfig();
    REQUIRE(selector.strategy == david303ttl::wfcTTL::selection::Strategy::MaxMin);
    REQUIRE(selector.targetCount == kSelectionConversionTargetCount);
    REQUIRE(selector.numBins == kSelectionConversionNumBins);
    REQUIRE(selector.similarityLimit == Approx(0.2f));
    REQUIRE(selector.balanceBy == david303ttl::wfcTTL::selection::BalanceAxis::Hybrid);
    REQUIRE(selector.seed == kSelectionConversionSeed);
    REQUIRE(selector.prefilterRules.minConfidence.has_value());
    REQUIRE(selector.prefilterRules.minConfidence.value() == Approx(0.7f));
    REQUIRE(selector.prefilterRules.centroidRangeHz.has_value());
    REQUIRE(selector.prefilterRules.f0RangeHz.has_value());

    ui::ExportSettings exportSettings{};
    exportSettings.frameLength = kSelectionConversionExportFrameLength;
    exportSettings.resamplerPolicy = david303ttl::wfcTTL::exporting::ResamplerPolicy::LinearFallback;
    exportSettings.ditherMode = david303ttl::wfcTTL::exporting::DitherMode::None;
    exportSettings.targetLengthCycles = true;
    exportSettings.sampleRate = core::constants::kExportSampleRate44k1;
    const auto packager = exportSettings.toPackagerConfig(std::filesystem::path{"exports"}, "export-y",
                                                          kSelectionConversionPackagingTargetCount);
    REQUIRE(packager.frameLength == kSelectionConversionExportFrameLength);
    REQUIRE(packager.targetCount == kSelectionConversionPackagingTargetCount);
    REQUIRE(packager.chainMultiplier == core::constants::kDefaultChainMultiplier);
    REQUIRE(packager.outputRoot == std::filesystem::path{"exports"});
    REQUIRE(packager.exportId == "export-y");
    REQUIRE(packager.writeTargetLengthCycles);
    REQUIRE(packager.sampleRate == core::constants::kExportSampleRate44k1);
    REQUIRE(packager.resamplerPolicy == david303ttl::wfcTTL::exporting::ResamplerPolicy::LinearFallback);
    REQUIRE(packager.ditherMode == david303ttl::wfcTTL::exporting::DitherMode::None);
    REQUIRE(packager.normalizationPolicy.peakTargetDbfs == Approx(core::constants::kNormalizationPeakTargetDbfs));
    REQUIRE_FALSE(packager.normalizationPolicy.allowClipping);
}

TEST_CASE("Settings text parsing consumes complete finite values", "[ui][settings][parsing]")
{
    bool ok = false;
    REQUIRE(ui::text_codec::parseOptionalInt("-42", ok) == -42);
    REQUIRE(ok);
    REQUIRE_FALSE(ui::text_codec::parseOptionalInt("42trailing", ok).has_value());
    REQUIRE_FALSE(ok);

    REQUIRE(ui::text_codec::parseOptionalFloat("0.75", ok) == Approx(0.75f));
    REQUIRE(ok);
    for (const auto invalid : {"1.5tail", "nan", "inf", "-inf"})
    {
        REQUIRE_FALSE(ui::text_codec::parseOptionalFloat(invalid, ok).has_value());
        REQUIRE_FALSE(ok);
    }

    const auto range = ui::text_codec::parseOptionalRange("10.5, 20.25", ok);
    REQUIRE(ok);
    REQUIRE((range == std::pair<float, float>{10.5f, 20.25f}));
    REQUIRE_FALSE(ui::text_codec::parseOptionalRange("1,2,3", ok).has_value());
    REQUIRE_FALSE(ok);
    REQUIRE_FALSE(ui::text_codec::parseOptionalRange("1,nan", ok).has_value());
    REQUIRE_FALSE(ok);
}

TEST_CASE("RuntimeSettings", "[ui][settings][runtime]")
{
    SECTION("Setters commit valid changes, reject invalid ones, validate and reset to defaults")
    {
        ui::RuntimeSettings runtime;
        auto detection = runtime.detection();
        detection.minCycleLength = kRuntimeDetectionMinCycleLength;
        detection.maxCycleLength = kRuntimeDetectionMaxCycleLength;
        REQUIRE(runtime.setDetectionSettings(detection));
        REQUIRE(runtime.detection().minCycleLength == kRuntimeDetectionMinCycleLength);
        REQUIRE(runtime.detection().maxCycleLength == kRuntimeDetectionMaxCycleLength);

        auto selection = runtime.selection();
        selection.targetCount = kRuntimeSelectionTargetCount;
        selection.numBins = kRuntimeSelectionValidationNumBins;
        REQUIRE(runtime.setSelectionSettings(selection));
        REQUIRE(runtime.selection().targetCount == kRuntimeSelectionTargetCount);
        REQUIRE(runtime.selection().numBins == kRuntimeSelectionValidationNumBins);

        const auto originalExport = runtime.exportSettings();
        auto invalidExport = runtime.exportSettings();
        invalidExport.frameLength = kExportFrameLengthValidation;
        REQUIRE_FALSE(runtime.setExportSettings(invalidExport));
        REQUIRE(runtime.exportSettings().frameLength == originalExport.frameLength);
        auto validExport = runtime.exportSettings();
        validExport.frameLength = kRuntimeExportResetFrameLength;
        REQUIRE(runtime.setExportSettings(validExport));
        REQUIRE(runtime.exportSettings().frameLength == kRuntimeExportResetFrameLength);

        auto reversed = runtime.detection();
        reversed.minCycleLength = kCrossFieldDetectionMinCycleLength;
        reversed.maxCycleLength = kCrossFieldDetectionMaxCycleLength;
        REQUIRE_FALSE(runtime.setDetectionSettings(reversed));
        REQUIRE(runtime.detection().minCycleLength == kRuntimeDetectionMinCycleLength);
        auto outOfRange = runtime.selection();
        outOfRange.targetCount = 0;
        REQUIRE_FALSE(runtime.setSelectionSettings(outOfRange));
        REQUIRE(runtime.selection().targetCount == kRuntimeSelectionTargetCount);
        REQUIRE(runtime.validate().isValid);

        runtime.resetToDefaults();
        REQUIRE(runtime.detection().minCycleLength == ui::DetectionSettings::defaults().minCycleLength);
        REQUIRE(runtime.selection().numBins == ui::SelectionSettings::defaults().numBins);
        REQUIRE(runtime.exportSettings().frameLength == ui::ExportSettings::defaults().frameLength);
    }

    SECTION("A runtime holding an invalid export rolls back detection and selection changes")
    {
        ui::RuntimeSettings runtime;
        ui::RuntimeSettingsSnapshot snapshot{};
        snapshot.export_.frameLength = kExportFrameLengthValidation;
        runtime.restoreFromSnapshot(snapshot);

        const auto detection = runtime.detection();
        auto candidate = detection;
        candidate.minCycleLength = kRuntimeDetectionFallbackMinCycleLength;
        REQUIRE_FALSE(runtime.setDetectionSettings(candidate));
        REQUIRE(runtime.detection().minCycleLength == detection.minCycleLength);

        const auto selection = runtime.selection();
        auto selectionCandidate = selection;
        selectionCandidate.targetCount = kRuntimeSelectionInvalidTargetCount;
        REQUIRE_FALSE(runtime.setSelectionSettings(selectionCandidate));
        REQUIRE(runtime.selection().targetCount == selection.targetCount);
    }

    SECTION("Pipeline settings apply or reject as one transaction")
    {
        ui::RuntimeSettings runtime;
        auto detection = runtime.detection();
        detection.minCycleLength = kRuntimeDetectionMinCycleLength;
        detection.maxCycleLength = kRuntimeDetectionMaxCycleLength;
        auto selection = runtime.selection();
        selection.seed += 1;
        auto exportSettings = runtime.exportSettings();
        exportSettings.cycleFilenameTemplate += "_preset";

        REQUIRE(runtime.setPipelineSettings(detection, selection, exportSettings));
        REQUIRE(runtime.detection() == detection);
        REQUIRE(runtime.selection() == selection);
        REQUIRE(runtime.exportSettings() == exportSettings);

        auto invalidDetection = detection;
        invalidDetection.maxCycleLength = kInvalidDetectionMaxCycleLength;
        auto changedSelection = selection;
        changedSelection.seed += 1;
        auto changedExport = exportSettings;
        changedExport.cycleFilenameTemplate += "_rejected";

        REQUIRE_FALSE(runtime.setPipelineSettings(invalidDetection, changedSelection, changedExport));
        REQUIRE(runtime.detection() == detection);
        REQUIRE(runtime.selection() == selection);
        REQUIRE(runtime.exportSettings() == exportSettings);
    }
}
