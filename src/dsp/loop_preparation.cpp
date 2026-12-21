// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/loop_preparation.h"
#include "dsp/signal_primitives.h"

#include <algorithm>
#include <cmath>

#include "core/constants.h"
#include "dsp/analysis.h"
#include "dsp/loop_conditioning.h"

namespace david303ttl::wfcTTL::dsp {

using david303ttl::wfcTTL::core::Error;
using david303ttl::wfcTTL::core::ErrorCode;
using david303ttl::wfcTTL::core::Result;

namespace constants = david303ttl::wfcTTL::core::constants;
namespace signal_primitives_ns = david303ttl::wfcTTL::dsp::signal_primitives;

namespace {

constexpr size_t kNoPhaseOffset = 0U;
constexpr size_t kNoLength = 0U;
constexpr double kDcRemovalReportMeanThresholdMultiplier = 100.0;
constexpr double kDcRemovalReportMeanThreshold =
    kDcRemovalReportMeanThresholdMultiplier * static_cast<double>(constants::kEpsilon);

[[nodiscard]] bool removeDcOffsetInPlaceWithReport(std::span<float> samples)
{
    if (samples.empty()) {
        return false;
    }

    const auto mean = signal_primitives_ns::computeMean(samples);

    if (std::abs(mean) <= kDcRemovalReportMeanThreshold) {
        return false;
    }

    signal_primitives_ns::subtractScalarInPlace(samples, mean);

    return true;
}

}

Result<void> validateLoopPreparationConfig(const LoopPreparationConfig& config)
{
    if (config.sourceSampleRate <= 0) {
        return Error{ErrorCode::InvalidAudio, "Source sample rate must be positive"};
    }

    if (config.targetSampleRate <= 0) {
        return Error{ErrorCode::InvalidAudio, "Target sample rate must be positive"};
    }

    if (config.targetFrameLength <= 0) {
        return Error{ErrorCode::InvalidAudio, "Target frame length must be positive"};
    }

    return {};
}

Result<std::vector<float>> prepareLoopForPlaybackOrExport(
    std::span<const float> input,
    const LoopPreparationConfig& config,
    LoopPreparationReport* report)
{
    if (report != nullptr) {
        report->inputLength = input.size();
        report->outputLength = kNoLength;
        report->usedFallbackResampler = false;
        report->phaseAlignmentOffset = kNoPhaseOffset;
        report->dcRemoved = false;
    }

    if (input.empty()) {
        return Error{ErrorCode::InvalidAudio, "Input span is empty"};
    }

    auto configResult = validateLoopPreparationConfig(config);
    if (!configResult) {
        return configResult.error();
    }

    std::vector<float> working(input.begin(), input.end());

    if (config.removeDc) {
        const bool dcRemoved = removeDcOffsetInPlaceWithReport(working);
        if (report != nullptr) {
            report->dcRemoved = dcRemoved;
        }
    }

    if (config.phaseAlign) {
        const auto aligned = phaseAlignInPlace(working);
        if (!aligned) {
            return aligned.error();
        }
        if (report != nullptr) {
            report->phaseAlignmentOffset = aligned.value();
        }
    }

    const double sampleRateRatio = static_cast<double>(config.targetSampleRate) /
                                   static_cast<double>(config.sourceSampleRate);
    const int effectiveTargetLength = static_cast<int>(std::round(
        static_cast<double>(config.targetFrameLength) * sampleRateRatio));

    std::vector<float> resampled;

    if (config.resamplerPolicy == exporting::ResamplerPolicy::HighQualityBandlimited) {
        auto result = resampleLoopBandlimited(working, effectiveTargetLength, constants::kResamplerKernelRadius);

        if (!result) {
            resampled = resampleLoopLinear(working, effectiveTargetLength);
            if (report != nullptr) {
                report->usedFallbackResampler = true;
            }
        } else {
            resampled = std::move(result.value());
        }
    } else {
        resampled = resampleLoopLinear(working, effectiveTargetLength);
        if (report != nullptr) {
            report->usedFallbackResampler = true;
        }
    }

    std::vector<float> output;
    if (effectiveTargetLength != config.targetFrameLength) {
        const bool usedFallback = (report != nullptr) && report->usedFallbackResampler;
        if (config.resamplerPolicy == exporting::ResamplerPolicy::HighQualityBandlimited && !usedFallback) {
            auto result = resampleLoopBandlimited(resampled, config.targetFrameLength, constants::kResamplerKernelRadius);
            if (!result) {
                output = resampleLoopLinear(resampled, config.targetFrameLength);
                if (report != nullptr) {
                    report->usedFallbackResampler = true;
                }
            } else {
                output = std::move(result.value());
            }
        } else {
            output = resampleLoopLinear(resampled, config.targetFrameLength);
        }
    } else {
        output = std::move(resampled);
    }

    if (report != nullptr) {
        report->outputLength = output.size();
    }

    return output;
}

}
