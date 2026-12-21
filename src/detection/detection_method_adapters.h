// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DETECTION_DETECTION_METHOD_ADAPTERS_H
#define DAVID303TTL_WFCTTL_DETECTION_DETECTION_METHOD_ADAPTERS_H

#include "detection_method.h"
#include "detector.h"

namespace david303ttl::wfcTTL::detection {

namespace constants {
    constexpr std::string_view kZeroCrossingMethodId = "zero_crossing";
    constexpr std::string_view kAutocorrelationMethodId = "autocorrelation";
    constexpr std::string_view kSpectralMethodId = "spectral";

    constexpr size_t kZeroCrossingMethodIndex = 0U;
    constexpr size_t kAutocorrelationMethodIndex = 1U;
    constexpr size_t kSpectralMethodIndex = 2U;
    constexpr size_t kDefaultMethodCount = 3U;
}

class ZeroCrossingMethodAdapter : public IDetectionMethod
{
  public:
    explicit ZeroCrossingMethodAdapter(ZeroCrossingDetector detector) noexcept;

    [[nodiscard]] std::string_view id() const noexcept override;

    [[nodiscard]] core::Result<std::optional<PeriodVote>> estimatePeriod(
        std::span<const float> frame,
        const DetectionMethodContext &context) const override;

  private:
    ZeroCrossingDetector detector_;
};

class AutocorrelationMethodAdapter : public IDetectionMethod
{
  public:
    explicit AutocorrelationMethodAdapter(AutocorrelationDetector detector) noexcept;

    [[nodiscard]] std::string_view id() const noexcept override;

    [[nodiscard]] core::Result<std::optional<PeriodVote>> estimatePeriod(
        std::span<const float> frame,
        const DetectionMethodContext &context) const override;

  private:
    AutocorrelationDetector detector_;
};

class SpectralMethodAdapter : public IDetectionMethod
{
  public:
    explicit SpectralMethodAdapter(SpectralDetector detector) noexcept;

    [[nodiscard]] std::string_view id() const noexcept override;

    [[nodiscard]] core::Result<std::optional<PeriodVote>> estimatePeriod(
        std::span<const float> frame,
        const DetectionMethodContext &context) const override;

  private:
    SpectralDetector detector_;
};

}

#endif
