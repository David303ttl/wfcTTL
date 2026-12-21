// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "detection/detection_method_adapters.h"

#include <utility>

namespace david303ttl::wfcTTL::detection {

namespace {

[[nodiscard]] core::Result<std::optional<PeriodVote>> invalidArgumentPeriodResult()
{
    return core::makeError(core::ErrorCode::InvalidArgument);
}

[[nodiscard]] bool hasConfig(const DetectionMethodContext &context) noexcept
{
    return context.config != nullptr;
}

}

ZeroCrossingMethodAdapter::ZeroCrossingMethodAdapter(ZeroCrossingDetector detector) noexcept
    : detector_(std::move(detector))
{
}

std::string_view ZeroCrossingMethodAdapter::id() const noexcept
{
    return constants::kZeroCrossingMethodId;
}

core::Result<std::optional<PeriodVote>> ZeroCrossingMethodAdapter::estimatePeriod(
    std::span<const float> frame,
    const DetectionMethodContext &context) const
{
    if (!hasConfig(context))
    {
        return invalidArgumentPeriodResult();
    }
    return detector_.estimatePeriod(frame, *context.config);
}

AutocorrelationMethodAdapter::AutocorrelationMethodAdapter(AutocorrelationDetector detector) noexcept
    : detector_(std::move(detector))
{
}

std::string_view AutocorrelationMethodAdapter::id() const noexcept
{
    return constants::kAutocorrelationMethodId;
}

core::Result<std::optional<PeriodVote>> AutocorrelationMethodAdapter::estimatePeriod(
    std::span<const float> frame,
    const DetectionMethodContext &context) const
{
    if (!hasConfig(context))
    {
        return invalidArgumentPeriodResult();
    }
    return detector_.estimatePeriod(frame, *context.config);
}

SpectralMethodAdapter::SpectralMethodAdapter(SpectralDetector detector) noexcept
    : detector_(std::move(detector))
{
}

std::string_view SpectralMethodAdapter::id() const noexcept
{
    return constants::kSpectralMethodId;
}

core::Result<std::optional<PeriodVote>> SpectralMethodAdapter::estimatePeriod(
    std::span<const float> frame,
    const DetectionMethodContext &context) const
{
    if (!hasConfig(context))
    {
        return invalidArgumentPeriodResult();
    }
    return detector_.estimatePeriod(frame, context.sampleRate, *context.config);
}

}
