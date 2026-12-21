// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_CONSTANTS_H
#define DAVID303TTL_WFCTTL_CORE_CONSTANTS_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace david303ttl::wfcTTL::core::constants {

constexpr int kDefaultSampleRate = 48000;
constexpr int kMinSourceSampleRate = 8000;
constexpr int kMaxSourceSampleRate = 192000;
constexpr int kCycleLengthReferenceSampleRate = 48000;

[[nodiscard]] constexpr bool isSupportedSampleRate(const double rate) noexcept
{
    return rate >= kMinSourceSampleRate && rate <= kMaxSourceSampleRate;
}

[[nodiscard]] inline int resolveProcessingSampleRate(const double deviceRate) noexcept
{
    return isSupportedSampleRate(deviceRate) ? static_cast<int>(deviceRate + 0.5) : kDefaultSampleRate;
}

[[nodiscard]] inline int scaleCycleLength(const int referenceSamples, const int sampleRate) noexcept
{
    const auto scaled = static_cast<long long>(referenceSamples) * sampleRate;
    return std::max(1, static_cast<int>((scaled + kCycleLengthReferenceSampleRate / 2) / kCycleLengthReferenceSampleRate));
}
constexpr int kDefaultFftSize = 2048;
constexpr float kDefaultZcHysteresisRatio = 0.03f;
constexpr float kEpsilon = 1.0e-10f;
constexpr float kMinInputRms = 1.0e-5f;
constexpr float kMinInputDurationSeconds = 0.25f;
constexpr int kMinValidCyclesForExport = 8;
constexpr float kConsensusWeightZeroCrossing = 0.2f;
constexpr float kConsensusWeightAutocorrelation = 0.5f;
constexpr float kConsensusWeightSpectral = 0.3f;
constexpr float kConsensusThreshold = 0.5f;
constexpr int kDefaultMaxCyclesModeC = 10000;
constexpr int kDefaultMinCycleLength = 64;
constexpr int kDefaultMaxCycleLength = 2048;
constexpr float kDefaultCycleLengthTolerance = 0.15f;
constexpr float kDetectionMinAutocorrelation = 0.3f;
constexpr int kDetectionMinPeriodSamples = 16;
constexpr int kDetectionFrameMaxCycleMultiplier = 3;
constexpr int kDetectionFrameMinSamples = 512;
constexpr int kDetectionFrameHopDivisor = 4;
constexpr int kDetectionLocalSubframeMaxPeriodSamples = 1024;
constexpr int kDetectionLocalSubframeSamples =
    kDetectionLocalSubframeMaxPeriodSamples * kDetectionFrameMaxCycleMultiplier;
constexpr float kDetectionAutocorrelationFirstPeakRatio = 0.92f;
constexpr int kDetectionSpectralMinFftSize = 4096;
constexpr int kDetectionSpectralEnergyReferenceFftSize = 8192;
constexpr int kDetectionSpectralEnergyMaxHalfWidthBins = 16;
constexpr int kDetectionSpectralMaxHarmonics = 8;
constexpr float kDetectionSpectralPeakFloorRatio = 0.05f;
constexpr float kDetectionSpectralPeakSnrRatio = 2.5f;
constexpr float kDetectionSpectralMissingHarmonicPenalty = 0.15f;
constexpr float kDetectionSpectralMissingFundamentalPenalty = 0.25f;
constexpr int kDetectionSpectralCandidateTopPeaks = 8;
constexpr int kDetectionSpectralMaxCandidateHarmonicDivisor = 4;
constexpr float kDetectionSpectralCandidateDedupeBins = 0.5f;
constexpr float kDetectionSpectralHarmonicMatchMinBins = 2.0f;
constexpr float kDetectionSpectralHarmonicMatchRatio = 0.03f;
constexpr float kDetectionSpectralEnergyMaxHarmonicGapRatio = 0.4f;
constexpr float kDetectionSpectralStrongPeakRatio = 0.10f;
constexpr float kDetectionZcMinToleranceFloor = 0.05f;
constexpr float kDetectionMaxBoundaryOffset = 0.1f;
constexpr float kDetectionNearNyquistRatio = 0.45f;
constexpr int kDetectionMinAnalysisFftSize = 256;
constexpr int kDetectionConsensusMaxSubmultipleFactor = 3;
constexpr float kDetectionAbruptPeriodJumpRatio = 0.25f;
constexpr double kDetectionWalkMaxHalfPeriodSnapRatio = 0.49;
constexpr int kDetectionWalkMinSnapToleranceSamples = 1;
constexpr float kDetectionAdaptiveToleranceMultiplierMax = 2.0f;
constexpr int kDetectionAutoPolarityCountMargin = 1;
constexpr double kDetectionAutoPolaritySlopeTieRatio = 0.05;
constexpr float kDetectionParabolicOffsetClamp = 0.5f;
constexpr float kDetectionLocalDetrendMeanDriftRatio = 0.05f;
constexpr float kDetectionSilenceThresholdRatio = 0.5f;
constexpr int kDetectionSilenceSplitMinSamples = 1024;
constexpr int kDetectionMinActiveRegionSamples = 256;
constexpr int kDefaultNumBins = 6;
constexpr int kDefaultTargetCount = 64;
constexpr float kDefaultSimilarityLimit = 0.9f;
constexpr int kDefaultSelectionSeed = 0;
constexpr int kDefaultChainLimit = 8;
constexpr int kSelectionMinBins = 1;
constexpr int kSelectionDefaultBinIndex = 0;
constexpr float kSelectionRangeMin = 0.0f;
constexpr float kSelectionRangeMax = 1.0f;
constexpr int kDefaultChainMultiplier = 1;
constexpr int kExportSampleRate44k1 = 44100;
constexpr int kFrameLenC3At44k1 = 337;
constexpr int kDigitaktFrameLenC3 = 367;

struct ExportRate
{
    int sampleRate;
    int frameLengthC3;
    std::string_view label;
};
constexpr std::array<ExportRate, 2> kExportRates{{{kExportSampleRate44k1, kFrameLenC3At44k1, "44.1 kHz"},
                                                  {kDefaultSampleRate, kDigitaktFrameLenC3, "48 kHz"}}};
constexpr std::array<int, 5> kDigitaktFrameCountOptions{4, 8, 16, 32, 64};
constexpr int kExportBitDepth = 16;
constexpr int kExportChannels = 1;
constexpr float kDefaultRolloffPercent = 0.85f;
constexpr int kResamplerKernelRadius = 8;
constexpr float kYinThreshold = 0.10f;
constexpr float kYinConfidenceFloor = 0.65f;
constexpr int kYinMinRepeatedPeriods = 4;
constexpr int kYinMinAnalysisSamples = 512;
constexpr float kOddEvenRatioMax = 1000.0f;
constexpr float kPipelineProgressAnalyzeWeight = 0.55f;
constexpr float kPipelineProgressSelectWeight = 0.15f;
constexpr float kPipelineProgressExportWeight = 0.30f;

constexpr float kProgressMin = 0.0f;
constexpr float kProgressMax = 1.0f;

constexpr float kPipelineProgressAnalyzeDecodeWeight = kPipelineProgressAnalyzeWeight * 0.2f;
constexpr float kPipelineProgressAnalyzeStartWeight = kPipelineProgressAnalyzeWeight * 0.4f;

constexpr int kCollisionSuffixWidth = 2;
constexpr int kDefaultCycleIdOffset = 1;
constexpr int kNoCycleId = 0;
constexpr int kCycleBoundaryOrigin = 0;
constexpr int kSampleIndexOrigin = 0;

constexpr float kZeroFloat = 0.0f;
constexpr float kHalfFloat = 0.5f;
constexpr float kUnityFloat = 1.0f;
constexpr int kZeroCount = 0;
constexpr float kParabolicDenominatorScale = 2.0f;
constexpr size_t kHalfSpectrumDivisor = 2U;

constexpr char kFileExtensionWav[] = ".wav";
constexpr std::array<std::string_view, 6> kImportAudioExtensions{".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg"};

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

constexpr int kMinValidCycleId = 1;

constexpr int kUiRecentFilesLimit = 20;
constexpr int kUiUndoHistoryDepth = 100;
constexpr int kUiDefaultTargetFrameCount = 8;
constexpr int kUiLayoutRowHeight = 24;
constexpr int kUiLayoutGap = 6;
constexpr int kUiLayoutFrameViewHeight = 180;
constexpr int kUiLayoutStatusHeight = 42;
constexpr int kUiLayoutFooterHeight = 46;
constexpr int kUiLayoutGlobalStatusHeight = 22;
constexpr int kUiLayoutSectionGap = 8;
constexpr int kUiLayoutCompactButtonWidth = 120;
constexpr int kUiListTextInset = 4;
constexpr int kUiPreviewGainTextBoxWidth = 64;
constexpr int kUiPreviewGainTextBoxHeight = 20;
constexpr int kUiDropdownSortWidth = 170;
constexpr char kSystemOutputDeviceId[] = "system-default";
constexpr float kPreviewGainMinDb = -60.0f;
constexpr float kPreviewGainMaxDb = 6.0f;
constexpr float kPreviewDefaultGainDb = -12.0f;

constexpr int kUiLayoutListMinHeight = 90;
constexpr int kUiLayoutFrameViewMinHeight = 120;
constexpr int kUiLayoutAdvancedContentRowHeight = 30;
constexpr int kUiLayoutSectionHeaderHeight = 28;
constexpr int kUiLayoutAdvancedViewportTopInset = 0;
constexpr int kUiLayoutAdvancedViewportBottomInset = 0;

constexpr int kDetectionMinCycleLengthMin = 64;
constexpr int kDetectionMinCycleLengthMax = 4096;
constexpr int kDetectionMaxCycleLengthMin = 64;
constexpr int kDetectionMaxCycleLengthMax = 8192;
constexpr float kDetectionCycleLengthToleranceMin = 0.0f;
constexpr float kDetectionCycleLengthToleranceMax = 1.0f;
constexpr float kDetectionZcHysteresisRatioMin = 0.0f;
constexpr float kDetectionZcHysteresisRatioMax = 0.5f;
constexpr float kDetectionConsensusThresholdMin = 0.0f;
constexpr float kDetectionConsensusThresholdMax = 1.0f;
constexpr float kDetectionMinCycleRmsMin = 0.0f;
constexpr float kDetectionMinCycleRmsMax = 1.0f;
constexpr float kDetectionMaxBoundaryOffsetMin = 0.0f;
constexpr float kDetectionMaxBoundaryOffsetMax = 1.0f;
constexpr int kDetectionMaxCyclesModeCMin = 100;
constexpr int kDetectionMaxCyclesModeCMax = 50000;

constexpr int kSelectionTargetCountMin = 1;
constexpr int kSelectionChainMultiplierMin = 1;
constexpr int kSelectionChainMultiplierMax = 64;
constexpr int kSelectionTargetCountMax = std::numeric_limits<int>::max() / kSelectionChainMultiplierMax;
constexpr int kSelectionNumBinsMin = 1;
constexpr int kSelectionNumBinsMax = 16;
constexpr std::array<int, kSelectionNumBinsMax - kSelectionNumBinsMin + 1> kSelectionNumBinsOptions = [] {
    std::array<int, kSelectionNumBinsMax - kSelectionNumBinsMin + 1> values{};
    for (int value = kSelectionNumBinsMin; value <= kSelectionNumBinsMax; ++value)
    {
        values[static_cast<std::size_t>(value - kSelectionNumBinsMin)] = value;
    }
    return values;
}();
constexpr std::array<int, kSelectionChainMultiplierMax - kSelectionChainMultiplierMin + 1> kSelectionChainLimitOptions = [] {
    std::array<int, kSelectionChainMultiplierMax - kSelectionChainMultiplierMin + 1> values{};
    for (int value = kSelectionChainMultiplierMin; value <= kSelectionChainMultiplierMax; ++value)
    {
        values[static_cast<std::size_t>(value - kSelectionChainMultiplierMin)] = value;
    }
    return values;
}();
constexpr float kSelectionSimilarityLimitMin = 0.0f;
constexpr float kSelectionSimilarityLimitMax = 1.0f;

constexpr float kNormalizationPeakTargetDbfs = -0.1f;
constexpr float kNormalizationPeakTargetDbfsMin = -24.0f;
constexpr float kNormalizationPeakTargetDbfsMax = 0.0f;
constexpr float kNormalizationDbToLinearFactor = 20.0f;
constexpr float kNormalizationSilenceThreshold = 1.0e-12f;
constexpr bool kNormalizationAllowClipping = false;

constexpr int kAvxLaneCount = 8;
constexpr int kCpuLeafFeatures = 1;
constexpr int kCpuLeafExtendedFeatures = 7;
constexpr int kCpuSubleafZero = 0;
constexpr int kCpuidEcxRegisterIndex = 2;
constexpr int kCpuidEbxRegisterIndex = 1;
constexpr std::size_t kAvxAlignmentBytes = 32U;
constexpr int kBitOsxsave = 27;
constexpr int kBitAvx = 28;
constexpr int kBitAvx2 = 5;
constexpr int kBitSse41 = 19;
constexpr int kBitFma = 12;
constexpr int kXcrIndexXcr0 = 0;
constexpr uint64_t kYmmStateMask = 0x6ULL;

constexpr uint64_t kSeedMask31Bit = 0x7fffffffU;
constexpr char kSeedStageSelect[] = "select";
constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
constexpr uint64_t kHashMixConstantA = 0xff51afd7ed558ccdULL;
constexpr uint64_t kHashMixConstantB = 0xc4ceb9fe1a85ec53ULL;
constexpr unsigned int kHashMixShiftBits = 33U;

constexpr std::string_view kSupportedExportFrameCountsText = "4/8/16/32/64";

[[nodiscard]] constexpr const ExportRate *findExportRate(const int sampleRate) noexcept
{
    for (const auto &rate : kExportRates)
    {
        if (rate.sampleRate == sampleRate)
        {
            return &rate;
        }
    }
    return nullptr;
}

[[nodiscard]] constexpr std::array<int, 7> exportFrameLengths(const int sampleRate) noexcept
{
    const auto *rate = findExportRate(sampleRate);
    const int c3 = rate != nullptr ? rate->frameLengthC3 : kDigitaktFrameLenC3;
    return {128, 256, c3, 512, 2 * c3, 1024, 2048};
}

[[nodiscard]] inline bool isSupportedExportFrameLength(const int length, const int sampleRate) noexcept
{
    const auto lengths = exportFrameLengths(sampleRate);
    return std::find(lengths.begin(), lengths.end(), length) != lengths.end();
}

[[nodiscard]] constexpr std::string_view tunedNote(const int length) noexcept
{
    for (const auto &rate : kExportRates)
    {
        if (length == rate.frameLengthC3)
        {
            return "C3";
        }
        if (length == 2 * rate.frameLengthC3)
        {
            return "C2";
        }
    }
    return {};
}

[[nodiscard]] inline bool isSupportedExportFrameCount(const int count) noexcept
{
    return std::find(kDigitaktFrameCountOptions.begin(), kDigitaktFrameCountOptions.end(), count) !=
           kDigitaktFrameCountOptions.end();
}

[[nodiscard]] inline int computeMaxVisibleChainMultiplier(const int poolSize, const int targetCount) noexcept
{
    if (targetCount < kMinValidCycleId)
    {
        return kSelectionChainMultiplierMin;
    }

    const auto feasibleMultiplier = poolSize / targetCount;
    const auto clampedToPool = std::max(kSelectionChainMultiplierMin, feasibleMultiplier);
    return std::clamp(clampedToPool, kSelectionChainMultiplierMin, kSelectionChainMultiplierMax);
}

[[nodiscard]] inline int clampRequestedChainMultiplier(const int requestedMultiplier, const int poolSize,
                                                       const int targetCount) noexcept
{
    const auto requested = std::clamp(requestedMultiplier, kSelectionChainMultiplierMin, kSelectionChainMultiplierMax);
    return std::min(requested, computeMaxVisibleChainMultiplier(poolSize, targetCount));
}

}

#endif
