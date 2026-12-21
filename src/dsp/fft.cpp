// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/fft.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include "core/constants.h"

namespace david303ttl::wfcTTL::dsp {

namespace {

constexpr float kHammingAlpha = 0.54f;
constexpr float kHammingBeta = 0.46f;
constexpr size_t kMinimumFftSize = 2U;
constexpr size_t kUnitStep = 1U;
constexpr size_t kHashCombineMagic = 0x9e3779b9U;
constexpr unsigned int kHashCombineLeftShift = 6U;
constexpr unsigned int kHashCombineRightShift = 2U;

void hashCombine(size_t &seed, const size_t value) noexcept
{
    seed ^= value + kHashCombineMagic + (seed << kHashCombineLeftShift) + (seed >> kHashCombineRightShift);
}

bool isPowerOfTwo(const size_t value) noexcept
{
    return value != 0U && (value & (value - kUnitStep)) == 0U;
}

core::Result<std::vector<float>> makeWindow(const size_t size, const WindowType type)
{
    if (!isPowerOfTwo(size) || size < kMinimumFftSize)
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    std::vector<float> window(size, core::constants::kZeroFloat);
    const auto denominator = static_cast<float>(size - kUnitStep);
    for (size_t index = 0; index < size; ++index)
    {
        const auto phase = (core::constants::kTwoPi * static_cast<float>(index)) / denominator;
        switch (type)
        {
        case WindowType::Hann:
            window[index] = core::constants::kHalfFloat * (core::constants::kUnityFloat - std::cos(phase));
            break;
        case WindowType::Hamming:
            window[index] = kHammingAlpha - kHammingBeta * std::cos(phase);
            break;
        }
    }
    return window;
}

}

FftPlan::FftPlan(const size_t size)
    : size_(size), bitReversed_(size), twiddles_(size / core::constants::kHalfSpectrumDivisor)
{
}

core::Result<FftPlan> FftPlan::create(const size_t size)
{
    if (!isPowerOfTwo(size) || size < kMinimumFftSize)
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    auto plan = FftPlan(size);
    plan.initialize();
    return plan;
}

core::Result<std::shared_ptr<const FftPlan>> FftPlan::cached(const size_t size)
{
    static std::mutex cacheMutex;
    static std::unordered_map<size_t, std::shared_ptr<const FftPlan>> planCache;

    {
        std::scoped_lock lock(cacheMutex);
        if (const auto it = planCache.find(size); it != planCache.end())
        {
            return it->second;
        }
    }

    auto plan = create(size);
    if (!plan)
    {
        return plan.error();
    }

    auto sharedPlan = std::make_shared<FftPlan>(std::move(plan.value()));
    std::scoped_lock lock(cacheMutex);
    auto [it, inserted] = planCache.emplace(size, std::move(sharedPlan));
    return it->second;
}

void FftPlan::initialize()
{
    const auto bits = static_cast<size_t>(std::log2(static_cast<double>(size_)));
    for (size_t index = 0; index < size_; ++index)
    {
        size_t reversed = 0;
        for (size_t bit = 0; bit < bits; ++bit)
        {
            reversed = (reversed << 1U) | ((index >> bit) & 1U);
        }
        bitReversed_[index] = reversed;
    }

    for (size_t index = 0; index < twiddles_.size(); ++index)
    {
        const auto angle = -core::constants::kTwoPi * static_cast<float>(index) / static_cast<float>(size_);
        twiddles_[index] = {std::cos(angle), std::sin(angle)};
    }
}

void FftPlan::execute(const std::span<const float> input, WorkBuffer &workBuffer,
                      std::vector<std::complex<float>> &output) const
{
    workBuffer.ensureComplex(size_);
    output.resize(size_);

    for (size_t index = 0; index < size_; ++index)
    {
        workBuffer.complex[index] = index < input.size()
                                        ? std::complex<float>(input[index], core::constants::kZeroFloat)
                                        : std::complex<float>(core::constants::kZeroFloat,
                                                              core::constants::kZeroFloat);
    }

    transform(std::span(workBuffer.complex).first(size_), output);
}

void FftPlan::transform(const std::span<const std::complex<float>> input,
                        const std::span<std::complex<float>> output) const
{
    for (size_t index = 0; index < size_; ++index)
    {
        output[index] = input[bitReversed_[index]];
    }

    for (size_t len = kMinimumFftSize; len <= size_; len <<= 1U)
    {
        const auto half = len >> 1U;
        const auto step = size_ / len;
        for (size_t start = 0; start < size_; start += len)
        {
            for (size_t index = 0; index < half; ++index)
            {
                const auto twiddle = twiddles_[index * step] * output[start + index + half];
                const auto even = output[start + index];
                output[start + index] = even + twiddle;
                output[start + index + half] = even - twiddle;
            }
        }
    }
}

SpectralAnalyzer::SpectralAnalyzer(FftPlan plan, std::vector<float> window, const int sampleRate,
                                   const float rolloffPercent)
    : plan_(std::move(plan)), window_(std::move(window)), sampleRate_(sampleRate),
      rolloffPercent_(rolloffPercent)
{
}

core::Result<SpectralAnalyzer> SpectralAnalyzer::create(const size_t fftSize, const int sampleRate,
                                                        const WindowType windowType,
                                                        const float rolloffPercent)
{
    if (sampleRate <= 0 || rolloffPercent <= core::constants::kZeroFloat ||
        rolloffPercent > core::constants::kUnityFloat)
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    const auto plan = FftPlan::create(fftSize);
    if (!plan)
    {
        return plan.error();
    }

    const auto window = makeWindow(fftSize, windowType);
    if (!window)
    {
        return window.error();
    }

    return SpectralAnalyzer(plan.value(), window.value(), sampleRate, rolloffPercent);
}

core::Result<std::shared_ptr<const SpectralAnalyzer>> SpectralAnalyzer::cached(const size_t fftSize,
                                                                               const int sampleRate,
                                                                               const WindowType windowType,
                                                                               const float rolloffPercent)
{
    struct CacheKey
    {
        size_t fftSize{0U};
        int sampleRate{0};
        int windowType{0};
        uint32_t rolloffBits{0U};

        bool operator==(const CacheKey &other) const noexcept = default;
    };

    struct CacheKeyHash
    {
        size_t operator()(const CacheKey &key) const noexcept
        {
            size_t h = std::hash<size_t>{}(key.fftSize);
            hashCombine(h, std::hash<int>{}(key.sampleRate));
            hashCombine(h, std::hash<int>{}(key.windowType));
            hashCombine(h, std::hash<uint32_t>{}(key.rolloffBits));
            return h;
        }
    };

    static std::mutex cacheMutex;
    static std::unordered_map<CacheKey, std::shared_ptr<const SpectralAnalyzer>, CacheKeyHash> analyzerCache;

    const auto rolloffBits = std::bit_cast<uint32_t>(rolloffPercent);
    const CacheKey key{fftSize, sampleRate, static_cast<int>(windowType), rolloffBits};
    {
        std::scoped_lock lock(cacheMutex);
        if (const auto it = analyzerCache.find(key); it != analyzerCache.end())
        {
            return it->second;
        }
    }

    auto analyzer = create(fftSize, sampleRate, windowType, rolloffPercent);
    if (!analyzer)
    {
        return analyzer.error();
    }

    auto shared = std::make_shared<SpectralAnalyzer>(std::move(analyzer.value()));
    std::scoped_lock lock(cacheMutex);
    auto [it, inserted] = analyzerCache.emplace(key, std::move(shared));
    return it->second;
}

core::Result<SpectralFeatures> SpectralAnalyzer::analyze(const std::span<const float> frame,
                                                         WorkBuffer &workBuffer) const
{
    if (frame.size() != plan_.size())
    {
        return core::makeError(core::ErrorCode::InternalRuntimeError);
    }

    workBuffer.ensureReal(frame.size());
    for (size_t index = 0; index < frame.size(); ++index)
    {
        const auto sample = frame[index];
        if (!std::isfinite(sample))
        {
            return core::makeError(core::ErrorCode::InvalidAudio);
        }

        workBuffer.real[index] = sample * window_[index];
    }

    plan_.execute(std::span<const float>(workBuffer.real.data(), frame.size()), workBuffer, workBuffer.fftOutput);
    const auto &bins = workBuffer.fftOutput;

    const auto binCount = (plan_.size() / core::constants::kHalfSpectrumDivisor) + kUnitStep;
    workBuffer.ensureMagnitudes(binCount);
    auto *magnitudes = workBuffer.magnitudes.data();
    const double binHz = static_cast<double>(sampleRate_) / static_cast<double>(plan_.size());

    double weightedMagnitude = 0.0;
    double magnitudeSum = 0.0;
    double logMagnitudeSum = 0.0;
    double energySum = 0.0;

    for (size_t index = 0; index < binCount; ++index)
    {
        const auto safeMagnitude = std::max(std::abs(bins[index]), core::constants::kEpsilon);
        magnitudes[index] = safeMagnitude;
        const auto frequency = binHz * static_cast<double>(index);
        const auto energy = static_cast<double>(safeMagnitude) * static_cast<double>(safeMagnitude);

        weightedMagnitude += static_cast<double>(safeMagnitude) * frequency;
        magnitudeSum += static_cast<double>(safeMagnitude);
        logMagnitudeSum += std::log(static_cast<double>(safeMagnitude));
        energySum += energy;
    }

    SpectralFeatures features{};
    features.centroidHz = magnitudeSum > 0.0
                              ? static_cast<float>(weightedMagnitude / magnitudeSum)
                              : core::constants::kZeroFloat;
    const auto geometricMean = std::exp(logMagnitudeSum / static_cast<double>(binCount));
    const auto arithmeticMean = magnitudeSum / static_cast<double>(binCount);
    features.flatness = static_cast<float>(geometricMean /
                                           (arithmeticMean + core::constants::kEpsilon));

    const auto targetEnergy = energySum * static_cast<double>(rolloffPercent_);
    double cumulativeEnergy = 0.0;
    for (size_t index = 0; index < binCount; ++index)
    {
        const auto mag = static_cast<double>(magnitudes[index]);
        cumulativeEnergy += mag * mag;
        if (cumulativeEnergy >= targetEnergy)
        {
            features.rolloffHz = static_cast<float>(binHz * static_cast<double>(index));
            break;
        }
    }

    if (magnitudeSum > 0.0)
    {
        const auto centroid = static_cast<double>(features.centroidHz);
        double weightedVariance = 0.0;
        for (size_t index = 0; index < binCount; ++index)
        {
            const auto mag = static_cast<double>(magnitudes[index]);
            const auto delta = (binHz * static_cast<double>(index)) - centroid;
            weightedVariance += mag * delta * delta;
        }
        features.bandwidthHz = static_cast<float>(std::sqrt(weightedVariance / magnitudeSum));
    }

    return features;
}

}
