// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/cycle_similarity.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "core/constants.h"
#include "dsp/fft.h"

namespace david303ttl::wfcTTL::dsp {

namespace {

constexpr size_t kAnalysisSize = 2048U;
constexpr size_t kCorrelationSize = 4U * kCycleShapeHarmonics;
constexpr size_t kMinimumCycleSamples = 2U;

[[nodiscard]] std::shared_ptr<const FftPlan> planOfSize(const size_t size)
{
    return FftPlan::cached(size).value();
}

}

CycleShape makeCycleShape(const std::span<const float> cycle)
{
    CycleShape shape;
    if (cycle.size() < kMinimumCycleSamples)
    {
        return shape;
    }

    std::vector<float> period(kAnalysisSize, 0.0f);
    const auto step = static_cast<double>(cycle.size()) / static_cast<double>(kAnalysisSize);
    for (size_t index = 0; index < kAnalysisSize; ++index)
    {
        const auto position = static_cast<double>(index) * step;
        const auto left = static_cast<size_t>(position);
        const auto fraction = static_cast<float>(position - static_cast<double>(left));
        const auto right = (left + 1U) % cycle.size();
        period[index] = cycle[left] + fraction * (cycle[right] - cycle[left]);
    }

    static const auto plan = planOfSize(kAnalysisSize);
    WorkBuffer workBuffer;
    std::vector<std::complex<float>> spectrum;
    plan->execute(period, workBuffer, spectrum);

    double energy = 0.0;
    for (size_t harmonic = 0; harmonic < kCycleShapeHarmonics; ++harmonic)
    {
        shape.harmonics[harmonic] = spectrum[harmonic + 1U];
        energy += static_cast<double>(std::norm(shape.harmonics[harmonic]));
    }

    const auto amplitude = static_cast<float>(std::sqrt(energy));
    if (!std::isfinite(amplitude) || amplitude <= core::constants::kEpsilon)
    {
        return CycleShape{};
    }
    for (auto &harmonic : shape.harmonics)
    {
        harmonic /= amplitude;
    }
    return shape;
}

float cycleSimilarity(const CycleShape &lhs, const CycleShape &rhs)
{
    static const auto plan = planOfSize(kCorrelationSize);

    std::array<std::complex<float>, kCorrelationSize> crossSpectrum{};
    for (size_t harmonic = 0; harmonic < kCycleShapeHarmonics; ++harmonic)
    {
        crossSpectrum[harmonic + 1U] = std::conj(lhs.harmonics[harmonic]) * rhs.harmonics[harmonic];
    }
    std::array<std::complex<float>, kCorrelationSize> correlation{};
    plan->transform(crossSpectrum, correlation);

    auto best = 0.0f;
    for (const auto &value : correlation)
    {
        best = std::max(best, value.real());
    }
    return std::min(best, 1.0f);
}

}
