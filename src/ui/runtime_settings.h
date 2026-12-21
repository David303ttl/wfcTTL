// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_RUNTIME_SETTINGS_H
#define DAVID303TTL_WFCTTL_UI_RUNTIME_SETTINGS_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/constants.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "pipeline/validation_result.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::ui {

enum class WorkerOperation
{
    Analyze,
    Reextract,
    AutoPick,
    Repick,
    GenerateChainSet,
    Export,
    SaveCycles
};

enum class SettingsTier
{
    Basic,
    Advanced
};

using ValidationResult = pipeline::ValidationResult;

struct DetectionSettings;
struct SelectionSettings;
struct ExportSettings;

struct DetectionSettings
{
    bool operator==(const DetectionSettings &) const = default;

    detection::Mode mode{detection::Mode::Analysis};

    int minCycleLength{core::constants::kDefaultMinCycleLength};

    int maxCycleLength{core::constants::kDefaultMaxCycleLength};

    float cycleLengthTolerance{core::constants::kDefaultCycleLengthTolerance};

    float zcHysteresisRatio{core::constants::kDefaultZcHysteresisRatio};

    detection::ZeroCrossingMode zcMode{detection::ZeroCrossingMode::Auto};

    bool adaptiveTolerance{false};

    float consensusThreshold{core::constants::kConsensusThreshold};

    float minCycleRms{core::constants::kMinInputRms};

    float maxBoundaryOffset{core::constants::kDetectionMaxBoundaryOffset};

    int maxCyclesModeC{core::constants::kDefaultMaxCyclesModeC};

    bool enableSpectral{true};

    [[nodiscard]] ValidationResult validate() const noexcept;

    [[nodiscard]] detection::Config toDetectorConfig(int sampleRate) const noexcept;

    [[nodiscard]] static DetectionSettings defaults() noexcept;
};

struct SelectionSettings
{
    bool operator==(const SelectionSettings &) const = default;

    selection::Strategy strategy{selection::Strategy::ThresholdUnique};

    int targetCount{core::constants::kDefaultTargetCount};

    selection::BalanceAxis balanceBy{selection::BalanceAxis::SpectralCentroid};

    int numBins{core::constants::kDefaultNumBins};

    float similarityLimit{core::constants::kDefaultSimilarityLimit};

    int seed{core::constants::kDefaultSelectionSeed};

    bool unbounded{false};

    int chainLimit{core::constants::kDefaultChainLimit};

    selection::PrefilterRules prefilterRules{};

    [[nodiscard]] ValidationResult validate() const noexcept;

    [[nodiscard]] selection::Config toSelectorConfig() const noexcept;

    [[nodiscard]] static SelectionSettings defaults() noexcept;
};

struct ExportSettings
{
    bool operator==(const ExportSettings &) const = default;

    int sampleRate{core::constants::kDefaultSampleRate};

    int frameLength{core::constants::kDigitaktFrameLenC3};

    exporting::ResamplerPolicy resamplerPolicy{exporting::ResamplerPolicy::HighQualityBandlimited};

    exporting::DitherMode ditherMode{exporting::DitherMode::Tpdf};

    bool targetLengthCycles{false};
    std::string cycleFilenameTemplate{"cycle_{group}{id}"};

    void setSampleRate(int rate) noexcept;

    [[nodiscard]] ValidationResult validate() const noexcept;

    [[nodiscard]] exporting::PackagingConfig toPackagerConfig(
        const std::filesystem::path& exportFolder,
        const std::string& exportId,
        int targetCountFromSelection) const;

    [[nodiscard]] static ExportSettings defaults() noexcept;
};

struct RuntimeSettingsSnapshot
{
    DetectionSettings detection;
    SelectionSettings selection;
    ExportSettings export_;

    [[nodiscard]] detection::Config toDetectorConfig(int sampleRate) const noexcept;

    [[nodiscard]] selection::Config toSelectorConfig() const noexcept;

    [[nodiscard]] exporting::PackagingConfig toPackagerConfig(
        const std::filesystem::path& exportFolder,
        const std::string& exportId) const;
};

class RuntimeSettings
{
public:
    RuntimeSettings() = default;

    [[nodiscard]] RuntimeSettingsSnapshot snapshot() const noexcept;

    void restoreFromSnapshot(const RuntimeSettingsSnapshot& snapshot) noexcept;

    [[nodiscard]] const DetectionSettings& detection() const noexcept;

    [[nodiscard]] bool setDetectionSettings(const DetectionSettings& settings) noexcept;

    [[nodiscard]] const SelectionSettings& selection() const noexcept;

    [[nodiscard]] bool setSelectionSettings(const SelectionSettings& settings) noexcept;

    [[nodiscard]] const ExportSettings& exportSettings() const noexcept;

    [[nodiscard]] bool setExportSettings(const ExportSettings& settings) noexcept;

    [[nodiscard]] bool setPipelineSettings(const DetectionSettings& detection,
                                           const SelectionSettings& selection,
                                           const ExportSettings& exportSettings) noexcept;

    [[nodiscard]] ValidationResult validate() const noexcept;

    void resetToDefaults() noexcept;

private:
    DetectionSettings detection_{};
    SelectionSettings selection_{};
    ExportSettings exportSettings_{};

};

}

#endif
