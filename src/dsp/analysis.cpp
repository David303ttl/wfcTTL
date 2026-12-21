// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/analysis.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "core/constants.h"
#include "core/error.h"
#include "core/numeric_utils.h"
#include "dsp/fft.h"
#include "dsp/work_buffer.h"

namespace david303ttl::wfcTTL::dsp {

namespace {

constexpr int kMinimumYinPeriodSamples = 2;
constexpr int kYinFftMinMaxTau = 64;
constexpr int kYinFftPadding = 2;
constexpr double kYinAutocorrelationScale = 2.0;

[[nodiscard]] int wrapIndex(const int index, const int size) noexcept
{
    if (size <= 0)
    {
        return 0;
    }
    const auto mod = index % size;
    return mod < 0 ? mod + size : mod;
}

[[nodiscard]] float sinc(const float x) noexcept
{
    if (std::abs(x) <= core::constants::kEpsilon)
    {
        return core::constants::kUnityFloat;
    }
    const auto px = core::constants::kPi * x;
    return std::sin(px) / px;
}

[[nodiscard]] float hannWindowedSinc(const float distance, const int radius) noexcept
{
    if (radius <= 0)
    {
        return core::constants::kZeroFloat;
    }
    const auto absDistance = std::abs(distance);
    if (absDistance >= static_cast<float>(radius))
    {
        return core::constants::kZeroFloat;
    }
    const auto window = core::constants::kHalfFloat *
                        (core::constants::kUnityFloat +
                         std::cos((core::constants::kPi * distance) / static_cast<float>(radius)));
    return sinc(distance) * window;
}

void computeDirectYinDifference(const std::span<const float> signal, const int maxTau,
                                std::vector<float> &diff) noexcept
{
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        double sum = 0.0;
        for (size_t index = 0; index + static_cast<size_t>(tau) < signal.size(); ++index)
        {
            const auto delta = signal[index] - signal[index + static_cast<size_t>(tau)];
            sum += static_cast<double>(delta) * static_cast<double>(delta);
        }
        diff[static_cast<size_t>(tau)] = static_cast<float>(sum);
    }
}

[[nodiscard]] bool tryComputeYinDifferenceFft(const std::span<const float> signal, const int maxTau,
                                              std::vector<float> &diff)
{
    if (maxTau < kYinFftMinMaxTau)
    {
        return false;
    }

    const size_t signalSize = signal.size();
    const size_t fftSize =
        static_cast<size_t>(core::nextPowerOfTwo(signalSize + static_cast<size_t>(maxTau) + kYinFftPadding));
    const auto planResult = FftPlan::cached(fftSize);
    if (!planResult)
    {
        return false;
    }

    double mean = 0.0;
    for (const float sample : signal)
    {
        mean += static_cast<double>(sample);
    }
    mean /= static_cast<double>(signalSize);

    thread_local std::vector<float> centered;
    centered.resize(signalSize);
    thread_local std::vector<double> prefixEnergy;
    prefixEnergy.resize(signalSize + 1U);
    prefixEnergy[0U] = 0.0;
    for (size_t index = 0U; index < signalSize; ++index)
    {
        const float sampleCentered = static_cast<float>(static_cast<double>(signal[index]) - mean);
        centered[index] = sampleCentered;
        prefixEnergy[index + 1U] =
            prefixEnergy[index] + (static_cast<double>(sampleCentered) * static_cast<double>(sampleCentered));
    }

    thread_local WorkBuffer workBuffer;
    thread_local std::vector<std::complex<float>> spectrum;
    thread_local std::vector<float> powerSpectrum;
    thread_local std::vector<std::complex<float>> acfBins;

    planResult.value()->execute(centered, workBuffer, spectrum);
    powerSpectrum.resize(fftSize);
    for (size_t index = 0U; index < fftSize; ++index)
    {
        powerSpectrum[index] = std::norm(spectrum[index]);
    }
    planResult.value()->execute(powerSpectrum, workBuffer, acfBins);

    const double invFftSize = 1.0 / static_cast<double>(fftSize);
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        const double leftEnergy = prefixEnergy[signalSize - static_cast<size_t>(tau)];
        const double rightEnergy = prefixEnergy[signalSize] - prefixEnergy[static_cast<size_t>(tau)];
        const double crossCorr = static_cast<double>(acfBins[static_cast<size_t>(tau)].real()) * invFftSize;
        const double diffValue = std::max(0.0, leftEnergy + rightEnergy - (kYinAutocorrelationScale * crossCorr));
        diff[static_cast<size_t>(tau)] = static_cast<float>(diffValue);
    }
    return true;
}

}

core::Result<std::vector<float>> resampleLoopBandlimited(const std::span<const float> input,
                                                         const int targetLength,
                                                         const int kernelRadius)
{
    if (targetLength <= 0 || kernelRadius <= 0 || input.empty())
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }
    if (!core::allFinite(input))
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    std::vector<float> output(static_cast<size_t>(targetLength), core::constants::kZeroFloat);
    const auto sourceLength = static_cast<float>(input.size());
    const auto ratio = sourceLength / static_cast<float>(targetLength);

    for (int index = 0; index < targetLength; ++index)
    {
        const auto sourcePosition = static_cast<float>(index) * ratio;
        const auto center = static_cast<int>(std::floor(sourcePosition));

        double weightedSum = 0.0;
        double totalWeight = 0.0;
        for (int tap = -kernelRadius + 1; tap <= kernelRadius; ++tap)
        {
            const auto sourceIndex = center + tap;
            const auto distance = sourcePosition - static_cast<float>(sourceIndex);
            const auto weight = hannWindowedSinc(distance, kernelRadius);
            if (weight == 0.0f)
            {
                continue;
            }

            const auto wrapped = wrapIndex(sourceIndex, static_cast<int>(input.size()));
            weightedSum += static_cast<double>(input[static_cast<size_t>(wrapped)]) * static_cast<double>(weight);
            totalWeight += static_cast<double>(weight);
        }

        if (std::abs(totalWeight) <= static_cast<double>(core::constants::kEpsilon))
        {
            const auto wrapped = wrapIndex(center, static_cast<int>(input.size()));
            output[static_cast<size_t>(index)] = input[static_cast<size_t>(wrapped)];
        }
        else
        {
            output[static_cast<size_t>(index)] = static_cast<float>(weightedSum / totalWeight);
        }
    }

    if (!core::allFinite(output))
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }
    return output;
}

std::vector<float> resampleLoopLinear(const std::span<const float> input, const int targetLength)
{
    std::vector<float> output(static_cast<size_t>(std::max(0, targetLength)), core::constants::kZeroFloat);
    if (targetLength <= 0 || input.empty())
    {
        return output;
    }

    const auto sourceLength = static_cast<float>(input.size());
    const auto ratio = sourceLength / static_cast<float>(targetLength);

    for (int index = 0; index < targetLength; ++index)
    {
        const auto sourcePosition = static_cast<float>(index) * ratio;
        const auto base = static_cast<int>(std::floor(sourcePosition));
        const auto frac = sourcePosition - static_cast<float>(base);

        const auto index0 = wrapIndex(base, static_cast<int>(input.size()));
        const auto index1 = wrapIndex(base + 1, static_cast<int>(input.size()));
        output[static_cast<size_t>(index)] =
            input[static_cast<size_t>(index0)] * (core::constants::kUnityFloat - frac) +
            input[static_cast<size_t>(index1)] * frac;
    }

    return output;
}

YinEstimate estimateFundamentalYin(const std::span<const float> signal, const int sampleRate,
                                   const int minPeriod, const int maxPeriod, const float threshold,
                                   const float confidenceFloor)
{
    YinEstimate estimate{};
    if (sampleRate <= 0 || minPeriod < kMinimumYinPeriodSamples || maxPeriod < minPeriod || signal.empty() ||
        !core::allFinite(signal))
    {
        return estimate;
    }

    const auto maxTau = std::min(maxPeriod, static_cast<int>(signal.size() / 2U) - 1);
    if (maxTau < minPeriod)
    {
        return estimate;
    }

    std::vector<float> diff(static_cast<size_t>(maxTau + 1), core::constants::kZeroFloat);
    if (!tryComputeYinDifferenceFft(signal, maxTau, diff))
    {
        computeDirectYinDifference(signal, maxTau, diff);
    }

    std::vector<float> cmnd(static_cast<size_t>(maxTau + 1), core::constants::kUnityFloat);
    double runningSum = 0.0;
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        runningSum += static_cast<double>(diff[static_cast<size_t>(tau)]);
        cmnd[static_cast<size_t>(tau)] =
            runningSum <= static_cast<double>(core::constants::kEpsilon)
                ? core::constants::kUnityFloat
                : (diff[static_cast<size_t>(tau)] * static_cast<float>(tau)) / static_cast<float>(runningSum);
    }

    int bestTau = 0;
    for (int tau = minPeriod; tau <= maxTau; ++tau)
    {
        if (cmnd[static_cast<size_t>(tau)] >= threshold)
        {
            continue;
        }
        bestTau = tau;
        while (bestTau + 1 <= maxTau &&
               cmnd[static_cast<size_t>(bestTau + 1)] < cmnd[static_cast<size_t>(bestTau)])
        {
            ++bestTau;
        }
        break;
    }

    if (bestTau == 0)
    {
        return estimate;
    }

    auto refinedTau = static_cast<float>(bestTau);
    if (bestTau > 1 && bestTau + 1 <= maxTau)
    {
        const auto a = cmnd[static_cast<size_t>(bestTau - 1)];
        const auto b = cmnd[static_cast<size_t>(bestTau)];
        const auto c = cmnd[static_cast<size_t>(bestTau + 1)];
        const auto denominator =
            core::constants::kParabolicDenominatorScale *
            (a - (core::constants::kParabolicDenominatorScale * b) + c);
        if (std::abs(denominator) > core::constants::kEpsilon)
        {
            refinedTau = static_cast<float>(bestTau) + ((a - c) / denominator);
        }
    }

    if (!std::isfinite(refinedTau) || refinedTau <= core::constants::kZeroFloat)
    {
        return estimate;
    }

    const auto confidence = std::clamp(core::constants::kUnityFloat - cmnd[static_cast<size_t>(bestTau)],
                                       core::constants::kZeroFloat,
                                       core::constants::kUnityFloat);
    if (confidence < confidenceFloor)
    {
        return estimate;
    }

    estimate.f0Hz = static_cast<float>(sampleRate) / refinedTau;
    estimate.confidence = confidence;
    estimate.periodSamples = refinedTau;
    estimate.valid = std::isfinite(estimate.f0Hz) && estimate.f0Hz > core::constants::kZeroFloat;
    return estimate;
}

float computeOddEvenHarmonicRatio(const std::span<const float> signal, const float f0Hz,
                                  const int sampleRate)
{
    if (signal.empty() || !core::allFinite(signal) || !std::isfinite(f0Hz) ||
        f0Hz <= core::constants::kZeroFloat || sampleRate <= 0)
    {
        return core::constants::kZeroFloat;
    }

    const auto nyquist = static_cast<float>(sampleRate) * core::constants::kHalfFloat;
    double oddEnergy = 0.0;
    double evenEnergy = 0.0;

    for (int harmonic = 1; (f0Hz * static_cast<float>(harmonic)) < nyquist; ++harmonic)
    {
        const auto frequency = f0Hz * static_cast<float>(harmonic);
        const double omega =
            (static_cast<double>(core::constants::kTwoPi) * static_cast<double>(frequency)) /
            static_cast<double>(sampleRate);
        const double cosStep = std::cos(omega);
        const double sinStep = std::sin(omega);
        double cosPhase = 1.0;
        double sinPhase = 0.0;

        double real = 0.0;
        double imag = 0.0;
        for (size_t index = 0; index < signal.size(); ++index)
        {
            const auto sample = static_cast<double>(signal[index]);
            real += sample * cosPhase;
            imag -= sample * sinPhase;
            const double nextCos = (cosPhase * cosStep) - (sinPhase * sinStep);
            const double nextSin = (sinPhase * cosStep) + (cosPhase * sinStep);
            cosPhase = nextCos;
            sinPhase = nextSin;
        }

        const auto energy = (real * real) + (imag * imag);
        if ((harmonic & 1) == 0)
        {
            evenEnergy += energy;
        }
        else
        {
            oddEnergy += energy;
        }
    }

    if (oddEnergy <= static_cast<double>(core::constants::kEpsilon) &&
        evenEnergy <= static_cast<double>(core::constants::kEpsilon))
    {
        return core::constants::kUnityFloat;
    }
    if (evenEnergy <= static_cast<double>(core::constants::kEpsilon))
    {
        return core::constants::kOddEvenRatioMax;
    }

    const auto ratio = static_cast<float>(oddEnergy / evenEnergy);
    if (!std::isfinite(ratio))
    {
        return core::constants::kOddEvenRatioMax;
    }
    return std::clamp(ratio, core::constants::kZeroFloat, core::constants::kOddEvenRatioMax);
}

}
