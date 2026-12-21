// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_FFT_H
#define DAVID303TTL_WFCTTL_DSP_FFT_H

#include <complex>
#include <memory>
#include <span>
#include <vector>

#include "core/constants.h"
#include "core/result.h"
#include "dsp/work_buffer.h"

namespace david303ttl::wfcTTL::dsp {

enum class WindowType
{
    Hann,
    Hamming
};

struct SpectralFeatures
{
    float centroidHz{0.0f};
    float flatness{0.0f};
    float rolloffHz{0.0f};
    float bandwidthHz{0.0f};
};

class FftPlan
{
  public:
    static core::Result<FftPlan> create(size_t size);
    static core::Result<std::shared_ptr<const FftPlan>> cached(size_t size);

    [[nodiscard]] size_t size() const noexcept { return size_; }
    void execute(std::span<const float> input, WorkBuffer &workBuffer,
                 std::vector<std::complex<float>> &output) const;

    void transform(std::span<const std::complex<float>> input, std::span<std::complex<float>> output) const;

  private:
    explicit FftPlan(size_t size);
    void initialize();

    size_t size_{0};
    std::vector<size_t> bitReversed_;
    std::vector<std::complex<float>> twiddles_;
};

class SpectralAnalyzer
{
  public:
    static core::Result<SpectralAnalyzer> create(size_t fftSize, int sampleRate,
                                                 WindowType windowType = WindowType::Hann,
                                                 float rolloffPercent =
                                                     core::constants::kDefaultRolloffPercent);
    static core::Result<std::shared_ptr<const SpectralAnalyzer>> cached(
        size_t fftSize, int sampleRate, WindowType windowType = WindowType::Hann,
        float rolloffPercent = core::constants::kDefaultRolloffPercent);

    [[nodiscard]] size_t fftSize() const noexcept { return plan_.size(); }
    [[nodiscard]] const std::vector<float> &window() const noexcept { return window_; }
    [[nodiscard]] core::Result<SpectralFeatures> analyze(std::span<const float> frame,
                                                         WorkBuffer &workBuffer) const;

  private:
    SpectralAnalyzer(FftPlan plan, std::vector<float> window, int sampleRate, float rolloffPercent);

    FftPlan plan_;
    std::vector<float> window_;
    int sampleRate_{0};
    float rolloffPercent_{core::constants::kDefaultRolloffPercent};
};

}

#endif
