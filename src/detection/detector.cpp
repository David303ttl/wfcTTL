// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detector.h"
#include "detection/detection_method_adapters.h"
#include "detection/detector_internal.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numeric>
#include <string_view>

#include "core/constants.h"
#include "core/numeric_utils.h"
#include "dsp/analysis.h"
#include "dsp/fft.h"
#include "dsp/primitives.h"
#include "dsp/work_buffer.h"

namespace david303ttl::wfcTTL::detection {

Detector::Detector()
{
    initializeDefaultMethods();
}

void Detector::initializeDefaultMethods()
{
    methods_.clear();
    methods_.reserve(constants::kDefaultMethodCount);
    methods_.push_back(std::make_unique<ZeroCrossingMethodAdapter>(ZeroCrossingDetector{}));
    methods_.push_back(std::make_unique<AutocorrelationMethodAdapter>(AutocorrelationDetector{}));
    methods_.push_back(std::make_unique<SpectralMethodAdapter>(SpectralDetector{}));
}

namespace {

using core::ErrorCode;
using core::Result;

constexpr int kMinPeriodSpanMultiplier = 2;
constexpr double kPeriodRangeRoundingSlack = 0.5;
constexpr double kHannWindowScale = 0.5;
constexpr double kPeriodSpanBoundaryCountFactor = 2.0;
constexpr float kSpectralMinBinPaddingRatio = 0.8f;
constexpr int kSpectralEnergyHalfWidthBins = 2;
constexpr int kMaxLagWindowNumerator = 2;
constexpr int kMaxLagWindowDenominator = 3;
constexpr int kMaxLagFftPadding = 2;
constexpr size_t kMinHalfSpectrumBins = 4U;
constexpr size_t kMinSpectralPeakBin = 2U;
constexpr size_t kMinCrossingsForInterval = 2U;
constexpr int kTailSegmentPaddingOffset = 2;
constexpr int kAutoPolarityRelativeMarginDivisor = 20;
constexpr float kInvalidAutocorrelationScore = -1.0f;
constexpr size_t kAnchorCancellationPollEntries = 4096U;

struct CenteredFrame
{
    std::vector<float> samples;
    float rms{0.0f};
    float peakAbs{0.0f};
};

[[nodiscard]] CenteredFrame centerFrameSamples(const std::span<const float> frame)
{
    CenteredFrame result;
    result.samples.resize(frame.size(), core::constants::kZeroFloat);
    if (frame.empty())
    {
        return result;
    }

    double sum = 0.0;
    for (const float sample : frame)
    {
        sum += static_cast<double>(sample);
    }
    const double mean = sum / static_cast<double>(frame.size());

    double energy = 0.0;
    float peak = 0.0f;
    for (size_t index = 0U; index < frame.size(); ++index)
    {
        const float centered = static_cast<float>(static_cast<double>(frame[index]) - mean);
        result.samples[index] = centered;
        energy += static_cast<double>(centered) * static_cast<double>(centered);
        peak = std::max(peak, std::abs(centered));
    }

    result.rms = static_cast<float>(std::sqrt(energy / static_cast<double>(frame.size())));
    result.peakAbs = peak;
    return result;
}

[[nodiscard]] float computeParabolicPeakOffset(const float left, const float center,
                                               const float right) noexcept
{
    const float denominator =
        core::constants::kParabolicDenominatorScale *
        (left - (core::constants::kParabolicDenominatorScale * center) + right);
    if (std::abs(denominator) <= core::constants::kEpsilon)
    {
        return core::constants::kZeroFloat;
    }
    return std::clamp((left - right) / denominator,
                      -core::constants::kDetectionParabolicOffsetClamp,
                      core::constants::kDetectionParabolicOffsetClamp);
}

[[nodiscard]] Result<std::optional<CenteredFrame>>
prepareCenteredFrame(const std::span<const float> frame, const Config &config)
{
    if (!core::allFinite(frame))
    {
        return core::makeError(ErrorCode::InvalidAudio);
    }

    if (config.maxCycleLength < core::constants::kDetectionMinPeriodSamples ||
        frame.size() < static_cast<size_t>(core::constants::kDetectionMinPeriodSamples *
                                           kMinPeriodSpanMultiplier))
    {
        return std::optional<CenteredFrame>{std::nullopt};
    }

    auto centered = centerFrameSamples(frame);
    if (centered.rms <= core::constants::kMinInputRms || centered.peakAbs <= core::constants::kEpsilon)
    {
        return std::optional<CenteredFrame>{std::nullopt};
    }

    return std::optional<CenteredFrame>{std::move(centered)};
}

[[nodiscard]] Result<std::vector<double>>
collectRefinedZeroCrossingPositions(const std::span<const float> signal,
                                    const dsp::ZeroCrossingDirection direction,
                                    const Config &config,
                                    const std::function<bool()> &cancelRequested = {})
{
    const auto crossingsResult =
        dsp::findZeroCrossings(signal, {direction, true, config.zcHysteresisRatio}, cancelRequested);
    if (!crossingsResult)
    {
        return crossingsResult.error();
    }

    const auto &crossings = crossingsResult.value();
    std::vector<double> subPositions;
    subPositions.reserve(crossings.size());
    for (size_t index = 0U; index < crossings.size(); ++index)
    {
        if (index % kAnchorCancellationPollEntries == 0U && cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const int searchFloor = index > 0U ? crossings[index - 1U] : 0;
        const auto position = detail::refineZeroCrossingPosition(
            signal, crossings[index], searchFloor, direction, cancelRequested);
        if (!position)
        {
            return position.error();
        }
        subPositions.push_back(position.value());
    }
    return subPositions;
}

struct RefinedAnchorSummary
{
    std::vector<int> anchors;
    int validPeriodCount{0};
    double meanCrossingSlope{0.0};
};

[[nodiscard]] Result<RefinedAnchorSummary>
collectRefinedAnchors(const std::span<const float> mono, const dsp::ZeroCrossingDirection direction,
                      const Config &config, const std::function<bool()> &cancelRequested = {})
{
    const auto positionsResult = collectRefinedZeroCrossingPositions(mono, direction, config, cancelRequested);
    if (!positionsResult)
    {
        return positionsResult.error();
    }

    RefinedAnchorSummary summary;
    const auto &positions = positionsResult.value();
    if (positions.empty() || mono.size() < kMinCrossingsForInterval)
    {
        return summary;
    }

    summary.anchors.reserve(positions.size());
    const int maxAnchorIndex = static_cast<int>(mono.size()) - 1;
    const int maxSlopeIndex = static_cast<int>(mono.size()) - 2;
    double slopeSum = 0.0;
    int slopeCount = 0;

    size_t positionIndex = 0U;
    for (const double refinedPos : positions)
    {
        if (positionIndex++ % kAnchorCancellationPollEntries == 0U && cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const int anchor = std::clamp(static_cast<int>(std::llround(refinedPos)), 0, maxAnchorIndex);
        if (!summary.anchors.empty() && anchor <= summary.anchors.back())
        {
            continue;
        }
        summary.anchors.push_back(anchor);

        const int slopeIdx = std::clamp(static_cast<int>(std::floor(refinedPos)), 0, maxSlopeIndex);
        slopeSum += static_cast<double>(std::abs(mono[static_cast<size_t>(slopeIdx + 1)] -
                                                 mono[static_cast<size_t>(slopeIdx)]));
        ++slopeCount;
    }

    const int minPeriod = core::constants::kDetectionMinPeriodSamples;
    const int maxPeriod = config.maxCycleLength;
    for (size_t index = 0U; index + 1U < summary.anchors.size(); ++index)
    {
        if (index % kAnchorCancellationPollEntries == 0U && cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const int period = summary.anchors[index + 1U] - summary.anchors[index];
        if (period >= minPeriod && period <= maxPeriod)
        {
            ++summary.validPeriodCount;
        }
    }

    summary.meanCrossingSlope =
        slopeCount > 0 ? slopeSum / static_cast<double>(slopeCount) : 0.0;
    return summary;
}

[[nodiscard]] Result<std::optional<PeriodVote>>
estimateZeroCrossingPeriodForDirection(const std::span<const float> centered,
                                       const dsp::ZeroCrossingDirection direction,
                                       const Config &config)
{
    const auto positionsResult = collectRefinedZeroCrossingPositions(centered, direction, config);
    if (!positionsResult)
    {
        return positionsResult.error();
    }

    const auto &subPositions = positionsResult.value();
    if (subPositions.size() < kMinCrossingsForInterval)
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const double minPeriod = static_cast<double>(core::constants::kDetectionMinPeriodSamples);
    const double maxPeriod = static_cast<double>(config.maxCycleLength);
    std::vector<double> validIntervals;
    validIntervals.reserve(subPositions.size() - 1U);
    for (size_t index = 0U; index + 1U < subPositions.size(); ++index)
    {
        const double interval = subPositions[index + 1U] - subPositions[index];
        if (interval >= (minPeriod - kPeriodRangeRoundingSlack) &&
            interval <= (maxPeriod + kPeriodRangeRoundingSlack))
        {
            validIntervals.push_back(interval);
        }
    }

    if (validIntervals.empty())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const double medianPeriod = detail::medianOf<double>(validIntervals);

    const double tolerance = static_cast<double>(
        std::max(core::constants::kDetectionZcMinToleranceFloor, config.cycleLengthTolerance));
    std::vector<double> inliers;
    inliers.reserve(validIntervals.size());
    double inlierSum = 0.0;
    for (const double interval : validIntervals)
    {
        if (std::abs(interval - medianPeriod) <= (medianPeriod * tolerance))
        {
            inliers.push_back(interval);
            inlierSum += interval;
        }
    }

    if (inliers.empty())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const double meanPeriod = inlierSum / static_cast<double>(inliers.size());
    if (meanPeriod < (minPeriod - kPeriodRangeRoundingSlack) ||
        meanPeriod > (maxPeriod + kPeriodRangeRoundingSlack))
    {
        return std::optional<PeriodVote>{std::nullopt};
    }
    const double clampedMeanPeriod = std::clamp(meanPeriod, minPeriod, maxPeriod);

    double madSum = 0.0;
    for (const double interval : inliers)
    {
        madSum += std::abs(interval - clampedMeanPeriod);
    }
    const double meanAbsDev = madSum / static_cast<double>(inliers.size());
    const float consistency = detail::clampUnit(
        core::constants::kUnityFloat - static_cast<float>((meanAbsDev / clampedMeanPeriod) / tolerance));

    const double expectedCoverable = std::max(
        clampedMeanPeriod,
        static_cast<double>(centered.size()) - (kPeriodSpanBoundaryCountFactor * clampedMeanPeriod));
    const float coverage = detail::clampUnit(static_cast<float>(inlierSum / expectedCoverable));
    const float inlierRatio = detail::clampUnit(
        static_cast<float>(inliers.size()) / static_cast<float>(std::max<size_t>(1U, subPositions.size() - 1U)));
    const float confidence = detail::clampUnit(consistency * std::min(coverage, inlierRatio));

    return std::optional<PeriodVote>{PeriodVote{static_cast<float>(clampedMeanPeriod), confidence}};
}

struct SpectralPeak
{
    float bin{0.0f};
    float magnitude{0.0f};
};

}

namespace detail {

core::Result<double> refineZeroCrossingPosition(const std::span<const float> signal, const int crossingIndex,
                                  const int searchFloor,
                                  const dsp::ZeroCrossingDirection direction,
                                  const std::function<bool()> &cancelRequested)
{
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    if (signal.size() < kMinCrossingsForInterval)
    {
        return static_cast<double>(crossingIndex);
    }

    const int upper = std::min(crossingIndex, static_cast<int>(signal.size()) - kTailSegmentPaddingOffset);
    const int lower = std::max(0, searchFloor);
    for (int index = upper; index >= lower; --index)
    {
        if ((upper - index) % static_cast<int>(kAnchorCancellationPollEntries) == 0 && cancelRequested &&
            cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const float current = signal[static_cast<size_t>(index)];
        const float next = signal[static_cast<size_t>(index + 1)];
        if (direction == dsp::ZeroCrossingDirection::Positive && current <= 0.0f && next > 0.0f)
        {
            const float delta = next - current;
            const double frac =
                delta > core::constants::kEpsilon ? static_cast<double>(-current / delta) : 0.0;
            return static_cast<double>(index) + std::clamp(frac, 0.0, 1.0);
        }
        if (direction == dsp::ZeroCrossingDirection::Negative && current >= 0.0f && next < 0.0f)
        {
            const float delta = current - next;
            const double frac =
                delta > core::constants::kEpsilon ? static_cast<double>(current / delta) : 0.0;
            return static_cast<double>(index) + std::clamp(frac, 0.0, 1.0);
        }
    }
    return static_cast<double>(crossingIndex);
}

core::Result<std::vector<int>> findConfiguredZeroCrossings(const std::span<const float> mono,
                                                           const Config &config,
                                                           const std::function<bool()> &cancelRequested)
{
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    if (config.zcMode == ZeroCrossingMode::Pos || config.zcMode == ZeroCrossingMode::Neg)
    {
        auto summary = collectRefinedAnchors(mono, toDirection(config.zcMode), config, cancelRequested);
        if (!summary)
        {
            return summary.error();
        }
        return summary.value().anchors;
    }

    auto positive = collectRefinedAnchors(mono, dsp::ZeroCrossingDirection::Positive, config, cancelRequested);
    if (!positive)
    {
        return positive.error();
    }

    auto negative = collectRefinedAnchors(mono, dsp::ZeroCrossingDirection::Negative, config, cancelRequested);
    if (!negative)
    {
        return negative.error();
    }

    const int posCount = positive.value().validPeriodCount;
    const int negCount = negative.value().validPeriodCount;
    const int countMargin = std::max(core::constants::kDetectionAutoPolarityCountMargin,
                                     std::min(posCount, negCount) / kAutoPolarityRelativeMarginDivisor);
    if (std::abs(posCount - negCount) > countMargin)
    {
        return posCount > negCount ? positive.value().anchors : negative.value().anchors;
    }

    if (posCount == 0 && negCount == 0)
    {
        return positive.value().anchors.size() >= negative.value().anchors.size()
                   ? positive.value().anchors
                   : negative.value().anchors;
    }

    const double slopeThreshold =
        positive.value().meanCrossingSlope *
        (1.0 + core::constants::kDetectionAutoPolaritySlopeTieRatio);
    return negative.value().meanCrossingSlope > slopeThreshold
               ? negative.value().anchors
               : positive.value().anchors;
}

int computeAnalysisFrameLength(const Config &config) noexcept
{
    return std::max(config.maxCycleLength * core::constants::kDetectionFrameMaxCycleMultiplier,
                    core::constants::kDetectionFrameMinSamples);
}

int computeAnalysisHopSamples(const int frameLength) noexcept
{
    return std::max(1, frameLength / core::constants::kDetectionFrameHopDivisor);
}

std::vector<AnalysisFrame> buildFrameGrid(const int regionStart, const int regionEnd, const Config &config)
{
    std::vector<AnalysisFrame> frames;
    if (regionEnd <= regionStart)
    {
        return frames;
    }

    const int regionLength = regionEnd - regionStart;
    if (regionLength < (core::constants::kDetectionMinPeriodSamples * kMinPeriodSpanMultiplier))
    {
        return frames;
    }

    const int targetFrameLength = computeAnalysisFrameLength(config);
    if (regionLength <= targetFrameLength)
    {
        frames.push_back(AnalysisFrame{regionStart, regionEnd, regionStart + (regionLength / kFrameCenterDivisor)});
        return frames;
    }

    const int hop = computeAnalysisHopSamples(targetFrameLength);
    frames.reserve(static_cast<size_t>(((regionLength - targetFrameLength) / hop) + kTailSegmentPaddingOffset));
    for (int offset = 0; offset + targetFrameLength <= regionLength; offset += hop)
    {
        const int start = regionStart + offset;
        const int end = start + targetFrameLength;
        frames.push_back(AnalysisFrame{start, end, start + (targetFrameLength / kFrameCenterDivisor)});
    }

    if (frames.back().endSample < regionEnd)
    {
        const int tailStart = regionEnd - targetFrameLength;
        frames.push_back(AnalysisFrame{tailStart, regionEnd, tailStart + (targetFrameLength / kFrameCenterDivisor)});
    }

    return frames;
}

}

Result<std::optional<PeriodVote>> ZeroCrossingDetector::estimatePeriod(const std::span<const float> frame,
                                                                       const Config &config) const
{
    const auto prepared = prepareCenteredFrame(frame, config);
    if (!prepared)
    {
        return prepared.error();
    }
    if (!prepared.value().has_value())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }
    const auto &centered = *prepared.value();

    if (config.zcMode == ZeroCrossingMode::Pos || config.zcMode == ZeroCrossingMode::Neg)
    {
        return estimateZeroCrossingPeriodForDirection(centered.samples, detail::toDirection(config.zcMode),
                                                      config);
    }

    const auto positiveVote =
        estimateZeroCrossingPeriodForDirection(centered.samples, dsp::ZeroCrossingDirection::Positive, config);
    if (!positiveVote)
    {
        return positiveVote.error();
    }

    const auto negativeVote =
        estimateZeroCrossingPeriodForDirection(centered.samples, dsp::ZeroCrossingDirection::Negative, config);
    if (!negativeVote)
    {
        return negativeVote.error();
    }

    if (!positiveVote.value().has_value())
    {
        return negativeVote.value();
    }
    if (!negativeVote.value().has_value())
    {
        return positiveVote.value();
    }

    return positiveVote.value()->confidence >= negativeVote.value()->confidence ? positiveVote.value()
                                                                               : negativeVote.value();
}

Result<std::optional<PeriodVote>> AutocorrelationDetector::estimatePeriod(const std::span<const float> frame,
                                                                          const Config &config) const
{
    const auto prepared = prepareCenteredFrame(frame, config);
    if (!prepared)
    {
        return prepared.error();
    }
    if (!prepared.value().has_value())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const int minLag = core::constants::kDetectionMinPeriodSamples;
    const int maxLag = std::min(
        config.maxCycleLength,
        static_cast<int>((frame.size() * static_cast<size_t>(kMaxLagWindowNumerator)) /
                         static_cast<size_t>(kMaxLagWindowDenominator)));
    if (maxLag < minLag)
    {
        return std::optional<PeriodVote>{std::nullopt};
    }
    const auto &centered = *prepared.value();

    const auto fftSize = static_cast<size_t>(
        core::nextPowerOfTwo(frame.size() + static_cast<size_t>(maxLag) + kMaxLagFftPadding));
    const auto planResult = dsp::FftPlan::cached(fftSize);
    if (!planResult)
    {
        return planResult.error();
    }
    const auto &plan = *planResult.value();

    dsp::WorkBuffer workBuffer;
    std::vector<std::complex<float>> spectrum;
    plan.execute(centered.samples, workBuffer, spectrum);

    std::vector<float> powerSpectrum(fftSize, core::constants::kZeroFloat);
    for (size_t index = 0U; index < fftSize; ++index)
    {
        powerSpectrum[index] = std::norm(spectrum[index]);
    }

    std::vector<std::complex<float>> acfBins;
    plan.execute(powerSpectrum, workBuffer, acfBins);

    std::vector<double> prefixEnergy(frame.size() + 1U, 0.0);
    for (size_t index = 0U; index < frame.size(); ++index)
    {
        const double value = static_cast<double>(centered.samples[index]);
        prefixEnergy[index + 1U] = prefixEnergy[index] + (value * value);
    }

    std::vector<float> normalizedAcf(static_cast<size_t>(maxLag + kTailSegmentPaddingOffset), core::constants::kZeroFloat);
    for (int lag = 1; lag <= maxLag + 1; ++lag)
    {
        const double rawCorrelation =
            static_cast<double>(acfBins[static_cast<size_t>(lag)].real()) / static_cast<double>(fftSize);
        const double leftEnergy = prefixEnergy[frame.size() - static_cast<size_t>(lag)];
        const double rightEnergy = prefixEnergy[frame.size()] - prefixEnergy[static_cast<size_t>(lag)];
        const double denom = std::sqrt(leftEnergy * rightEnergy);
        normalizedAcf[static_cast<size_t>(lag)] =
            denom > 0.0 ? static_cast<float>(rawCorrelation / denom) : core::constants::kZeroFloat;
    }

    bool seenNegative = false;
    float globalMax = kInvalidAutocorrelationScore;
    int globalMaxLag = 0;
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        const float score = normalizedAcf[static_cast<size_t>(lag)];
        if (score <= core::constants::kZeroFloat)
        {
            seenNegative = true;
        }
        if (seenNegative && lag >= minLag && score > globalMax)
        {
            globalMax = score;
            globalMaxLag = lag;
        }
    }

    if (!seenNegative || globalMax <= core::constants::kZeroFloat || globalMaxLag < minLag)
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const float peakThreshold = globalMax * core::constants::kDetectionAutocorrelationFirstPeakRatio;
    int selectedLag = 0;
    bool crossedZero = false;
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        const float current = normalizedAcf[static_cast<size_t>(lag)];
        if (current <= core::constants::kZeroFloat)
        {
            crossedZero = true;
        }
        if (!crossedZero || lag < minLag)
        {
            continue;
        }

        const float prev = normalizedAcf[static_cast<size_t>(lag - 1)];
        const float next = normalizedAcf[static_cast<size_t>(lag + 1)];
        if (current >= peakThreshold && current >= prev && current >= next)
        {
            selectedLag = lag;
            break;
        }
    }

    if (selectedLag == 0)
    {
        selectedLag = globalMaxLag;
    }

    const float left = normalizedAcf[static_cast<size_t>(selectedLag - 1)];
    const float center = normalizedAcf[static_cast<size_t>(selectedLag)];
    const float right = normalizedAcf[static_cast<size_t>(selectedLag + 1)];
    const float offset = computeParabolicPeakOffset(left, center, right);

    const float refinedPeriod = std::clamp(static_cast<float>(selectedLag) + offset,
                                           static_cast<float>(minLag), static_cast<float>(maxLag));
    const float confidence = detail::clampUnit(center);
    return std::optional<PeriodVote>{PeriodVote{refinedPeriod, confidence}};
}

Result<std::optional<PeriodVote>> SpectralDetector::estimatePeriod(const std::span<const float> frame,
                                                                   const int sampleRate,
                                                                   const Config &config) const
{
    if (!config.enableSpectral || sampleRate <= 0)
    {
        return core::allFinite(frame) ? Result<std::optional<PeriodVote>>{std::optional<PeriodVote>{std::nullopt}}
                                      : Result<std::optional<PeriodVote>>{core::makeError(ErrorCode::InvalidAudio)};
    }

    const auto prepared = prepareCenteredFrame(frame, config);
    if (!prepared)
    {
        return prepared.error();
    }
    if (!prepared.value().has_value())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }
    const auto &centered = *prepared.value();

    std::vector<float> windowed(frame.size(), core::constants::kZeroFloat);
    const double denominatorDenom = static_cast<double>(std::max<size_t>(1U, frame.size() - 1U));
    for (size_t index = 0U; index < frame.size(); ++index)
    {
        const double window =
            kHannWindowScale *
            (1.0 - std::cos((static_cast<double>(core::constants::kTwoPi) * static_cast<double>(index)) /
                            denominatorDenom));
        windowed[index] = centered.samples[index] * static_cast<float>(window);
    }

    const auto fftSize = static_cast<size_t>(
        core::nextPowerOfTwo(std::max<size_t>(frame.size() * kMinPeriodSpanMultiplier,
                                              core::constants::kDetectionSpectralMinFftSize)));
    const auto planResult = dsp::FftPlan::cached(fftSize);
    if (!planResult)
    {
        return planResult.error();
    }
    const auto &plan = *planResult.value();

    dsp::WorkBuffer workBuffer;
    std::vector<std::complex<float>> bins;
    plan.execute(windowed, workBuffer, bins);

    const size_t halfBins = fftSize / detail::kHalfSpectrumDivisor;
    const float minBin =
        static_cast<float>(fftSize) /
        (static_cast<float>(config.maxCycleLength) + static_cast<float>(kPeriodRangeRoundingSlack));
    const float maxPeriodBin =
        std::min(static_cast<float>(fftSize) * core::constants::kDetectionNearNyquistRatio,
                 static_cast<float>(fftSize) /
                     (static_cast<float>(core::constants::kDetectionMinPeriodSamples) -
                      static_cast<float>(kPeriodRangeRoundingSlack)));
    if (minBin >= maxPeriodBin || halfBins < kMinHalfSpectrumBins)
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    std::vector<float> magnitudes(halfBins, core::constants::kZeroFloat);
    double totalSpectrumEnergy = 0.0;
    double magnitudeSum = 0.0;
    const size_t minSearchBin = std::max(
        kMinSpectralPeakBin,
        static_cast<size_t>(std::max(0, static_cast<int>(std::floor(minBin * kSpectralMinBinPaddingRatio)))));
    for (size_t bin = 1U; bin < halfBins; ++bin)
    {
        const float mag = std::abs(bins[bin]);
        magnitudes[bin] = mag;
        totalSpectrumEnergy += static_cast<double>(mag) * static_cast<double>(mag);
        if (bin >= minSearchBin)
        {
            magnitudeSum += static_cast<double>(mag);
        }
    }

    if (totalSpectrumEnergy <= static_cast<double>(core::constants::kEpsilon))
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const size_t activeBinCount = std::max<size_t>(1U, halfBins - minSearchBin);
    const float meanMagnitude = static_cast<float>(magnitudeSum / static_cast<double>(activeBinCount));

    std::vector<SpectralPeak> rawPeaks;
    float maxPeakMagnitude = 0.0f;
    for (size_t bin = minSearchBin; bin + 1U < halfBins; ++bin)
    {
        const float left = magnitudes[bin - 1U];
        const float center = magnitudes[bin];
        const float right = magnitudes[bin + 1U];
        if (center >= left && center > right)
        {
            const float logLeft = std::log(std::max(left, core::constants::kEpsilon));
            const float logCenter = std::log(std::max(center, core::constants::kEpsilon));
            const float logRight = std::log(std::max(right, core::constants::kEpsilon));
            const float offset = computeParabolicPeakOffset(logLeft, logCenter, logRight);
            rawPeaks.push_back(SpectralPeak{static_cast<float>(bin) + offset, center});
            maxPeakMagnitude = std::max(maxPeakMagnitude, center);
        }
    }

    const float peakFloor =
        std::max(maxPeakMagnitude * core::constants::kDetectionSpectralPeakFloorRatio,
                 meanMagnitude * core::constants::kDetectionSpectralPeakSnrRatio);
    std::vector<SpectralPeak> peaks;
    for (const auto &peak : rawPeaks)
    {
        if (peak.magnitude >= peakFloor)
        {
            peaks.push_back(peak);
        }
    }

    if (peaks.empty())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    std::vector<SpectralPeak> peaksByMagnitude = peaks;
    std::sort(peaksByMagnitude.begin(), peaksByMagnitude.end(),
              [](const SpectralPeak &lhs, const SpectralPeak &rhs) {
                  return lhs.magnitude > rhs.magnitude;
              });

    std::vector<float> candidates;
    const size_t topCount = std::min<size_t>(
        peaksByMagnitude.size(), static_cast<size_t>(core::constants::kDetectionSpectralCandidateTopPeaks));
    for (size_t index = 0U; index < topCount; ++index)
    {
        for (int divisor = 1; divisor <= core::constants::kDetectionSpectralMaxCandidateHarmonicDivisor;
             ++divisor)
        {
            const float candidate = peaksByMagnitude[index].bin / static_cast<float>(divisor);
            if (candidate >= minBin && candidate <= maxPeriodBin)
            {
                candidates.push_back(candidate);
            }
        }
    }

    std::vector<SpectralPeak> topPeaksByBin(peaksByMagnitude.begin(),
                                            peaksByMagnitude.begin() + static_cast<std::ptrdiff_t>(topCount));
    std::sort(topPeaksByBin.begin(), topPeaksByBin.end(),
              [](const SpectralPeak &lhs, const SpectralPeak &rhs) { return lhs.bin < rhs.bin; });
    for (size_t i = 0U; i < topPeaksByBin.size(); ++i)
    {
        for (size_t j = i + 1U; j < topPeaksByBin.size(); ++j)
        {
            const float spacing = topPeaksByBin[j].bin - topPeaksByBin[i].bin;
            if (spacing >= minBin && spacing <= maxPeriodBin)
            {
                candidates.push_back(spacing);
            }
        }
    }

    if (candidates.empty())
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    std::sort(candidates.begin(), candidates.end());
    std::vector<float> uniqueCandidates;
    uniqueCandidates.reserve(candidates.size());
    for (const float candidate : candidates)
    {
        if (uniqueCandidates.empty() ||
            (candidate - uniqueCandidates.back()) > core::constants::kDetectionSpectralCandidateDedupeBins)
        {
            uniqueCandidates.push_back(candidate);
        }
    }

    double totalPeakEnergy = 0.0;
    for (const auto &peak : peaks)
    {
        totalPeakEnergy += static_cast<double>(peak.magnitude) * static_cast<double>(peak.magnitude);
    }
    if (totalPeakEnergy <= static_cast<double>(core::constants::kEpsilon))
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const float strongThreshold = maxPeakMagnitude * core::constants::kDetectionSpectralStrongPeakRatio;
    float bestScore = -std::numeric_limits<float>::max();
    float bestRefinedBin = 0.0f;
    int bestMaxHarmonic = 0;

    for (const float candidateBin : uniqueCandidates)
    {
        const int maxHarmonic = std::min(
            core::constants::kDetectionSpectralMaxHarmonics,
            static_cast<int>(std::floor(static_cast<float>(halfBins - kTailSegmentPaddingOffset) / candidateBin)));
        if (maxHarmonic <= 0)
        {
            continue;
        }

        double capturedEnergy = 0.0;
        double weightedF0Sum = 0.0;
        double weightSum = 0.0;
        int matchedCount = 0;
        int lastMatchedHarmonic = 0;
        bool hasFundamental = false;

        for (int harmonic = 1; harmonic <= maxHarmonic; ++harmonic)
        {
            const float targetBin = candidateBin * static_cast<float>(harmonic);
            const float tolerance =
                std::max(core::constants::kDetectionSpectralHarmonicMatchMinBins,
                         core::constants::kDetectionSpectralHarmonicMatchRatio * targetBin);
            const SpectralPeak *bestMatch = nullptr;
            for (const auto &peak : peaks)
            {
                if (std::abs(peak.bin - targetBin) <= tolerance &&
                    (bestMatch == nullptr || peak.magnitude > bestMatch->magnitude))
                {
                    bestMatch = &peak;
                }
            }

            if (bestMatch != nullptr)
            {
                capturedEnergy +=
                    static_cast<double>(bestMatch->magnitude) * static_cast<double>(bestMatch->magnitude);
                if (bestMatch->magnitude >= strongThreshold)
                {
                    ++matchedCount;
                    lastMatchedHarmonic = harmonic;
                    if (harmonic == 1)
                    {
                        hasFundamental = true;
                    }
                    const double magWeight = static_cast<double>(bestMatch->magnitude);
                    weightedF0Sum +=
                        magWeight * (static_cast<double>(bestMatch->bin) / static_cast<double>(harmonic));
                    weightSum += magWeight;
                }
            }
        }

        if (matchedCount == 0 || weightSum <= 0.0)
        {
            continue;
        }

        const float capturedRatio = static_cast<float>(capturedEnergy / totalPeakEnergy);
        const float missingFraction =
            lastMatchedHarmonic > 0
                ? static_cast<float>(lastMatchedHarmonic - matchedCount) / static_cast<float>(lastMatchedHarmonic)
                : core::constants::kUnityFloat;
        const float score = capturedRatio -
                            (core::constants::kDetectionSpectralMissingHarmonicPenalty * missingFraction) -
                            (hasFundamental ? core::constants::kZeroFloat
                                            : core::constants::kDetectionSpectralMissingFundamentalPenalty);
        const float refinedF0Bin = static_cast<float>(weightedF0Sum / weightSum);
        if (score > bestScore + core::constants::kEpsilon ||
            (std::abs(score - bestScore) <= core::constants::kEpsilon && refinedF0Bin > bestRefinedBin))
        {
            bestScore = score;
            bestRefinedBin = refinedF0Bin;
            bestMaxHarmonic = maxHarmonic;
        }
    }

    if (bestRefinedBin <= core::constants::kZeroFloat || bestMaxHarmonic <= 0)
    {
        return std::optional<PeriodVote>{std::nullopt};
    }

    const float rawPeriodSamples = static_cast<float>(fftSize) / bestRefinedBin;
    const float minAllowedPeriod = static_cast<float>(core::constants::kDetectionMinPeriodSamples);
    const float maxAllowedPeriod = static_cast<float>(config.maxCycleLength);
    if (rawPeriodSamples < (minAllowedPeriod - static_cast<float>(kPeriodRangeRoundingSlack)) ||
        rawPeriodSamples > (maxAllowedPeriod + static_cast<float>(kPeriodRangeRoundingSlack)))
    {
        return std::optional<PeriodVote>{std::nullopt};
    }
    const float periodSamples = std::clamp(rawPeriodSamples, minAllowedPeriod, maxAllowedPeriod);

    std::vector<bool> countedBin(halfBins, false);
    double harmonicEnergy = 0.0;
    const int fftHalfWidthScale = std::max(
        1, static_cast<int>(fftSize) / core::constants::kDetectionSpectralEnergyReferenceFftSize);
    const int scaledHalfWidth = std::clamp(
        kSpectralEnergyHalfWidthBins * fftHalfWidthScale,
        kSpectralEnergyHalfWidthBins,
        core::constants::kDetectionSpectralEnergyMaxHalfWidthBins);
    const int maxSafeHalfWidth = std::max(
        kSpectralEnergyHalfWidthBins,
        static_cast<int>(std::floor(
            bestRefinedBin * core::constants::kDetectionSpectralEnergyMaxHarmonicGapRatio)));
    const int halfWidth = std::min(maxSafeHalfWidth, scaledHalfWidth);
    for (int harmonic = 1; harmonic <= bestMaxHarmonic; ++harmonic)
    {
        const float targetBin = bestRefinedBin * static_cast<float>(harmonic);
        const int centerBin = static_cast<int>(std::lround(targetBin));
        const int lowBin = std::max(1, centerBin - halfWidth);
        const int highBin = std::min(static_cast<int>(halfBins) - 1, centerBin + halfWidth);
        for (int bin = lowBin; bin <= highBin; ++bin)
        {
            if (!countedBin[static_cast<size_t>(bin)])
            {
                countedBin[static_cast<size_t>(bin)] = true;
                const double mag = static_cast<double>(magnitudes[static_cast<size_t>(bin)]);
                harmonicEnergy += mag * mag;
            }
        }
    }

    const float confidence = detail::clampUnit(static_cast<float>(harmonicEnergy / totalSpectrumEnergy));
    return std::optional<PeriodVote>{PeriodVote{periodSamples, confidence}};
}

}
