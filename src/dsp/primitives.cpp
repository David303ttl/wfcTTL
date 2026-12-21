// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "dsp/primitives.h"

#include <algorithm>
#include <cmath>

#include "core/numeric_utils.h"

namespace david303ttl::wfcTTL::dsp {

namespace {

constexpr size_t kCancellationPollSamples = 65536U;

[[nodiscard]] bool cancellationRequested(const std::function<bool()> &cancelRequested)
{
    return cancelRequested && cancelRequested();
}

}

core::Result<std::vector<float>> removeDcOffset(const std::span<const float> input,
                                                WorkBuffer &workBuffer, const Dispatch dispatch)
{
    if (!core::allFinite(input))
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    workBuffer.ensureReal(input.size());
    auto output = std::span<float>(workBuffer.real.data(), input.size());

    if (input.empty())
    {
        return std::vector<float>{};
    }

    const auto mean = sum(input, dispatch) / static_cast<float>(input.size());
    subtract(input, mean, output, dispatch);
    return std::vector<float>(output.begin(), output.end());
}

core::Result<float> computeRms(const std::span<const float> input, const Dispatch dispatch)
{
    if (!core::allFinite(input))
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    if (input.empty())
    {
        return 0.0f;
    }

    const auto rms = std::sqrt(sumSquares(input, dispatch) / static_cast<float>(input.size()));
    return rms;
}

core::Result<float> computeRms(const core::AudioBuffer &buffer, WorkBuffer &workBuffer,
                               const Dispatch dispatch)
{
    const auto mono = buffer.getMono();
    if (!mono)
    {
        return mono.error();
    }

    workBuffer.ensureReal(mono.value().size());
    std::copy(mono.value().begin(), mono.value().end(), workBuffer.real.begin());
    return computeRms(std::span<const float>(workBuffer.real.data(), mono.value().size()), dispatch);
}

core::Result<std::vector<int>> findZeroCrossings(const std::span<const float> input,
                                                 const ZeroCrossingOptions options,
                                                 const std::function<bool()> &cancelRequested)
{
    if (cancellationRequested(cancelRequested))
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }
    float peakAbs = 0.0f;
    for (size_t start = 0U; start < input.size(); start += kCancellationPollSamples)
    {
        if (cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto end = std::min(input.size(), start + kCancellationPollSamples);
        for (size_t index = start; index < end; ++index)
        {
            if (!std::isfinite(input[index]))
            {
                return core::makeError(core::ErrorCode::InvalidAudio);
            }
            peakAbs = std::max(peakAbs, std::abs(input[index]));
        }
    }

    std::vector<int> crossings;
    if (input.size() < 2)
    {
        return crossings;
    }

    if (!options.useHysteresis)
    {
        for (size_t index = 0; index + 1 < input.size(); ++index)
        {
            if (index % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            const auto current = input[index];
            const auto next = input[index + 1];
            const auto positive = current <= 0.0f && next > 0.0f;
            const auto negative = current >= 0.0f && next < 0.0f;

            if ((options.direction == ZeroCrossingDirection::Positive && positive) ||
                (options.direction == ZeroCrossingDirection::Negative && negative) ||
                (options.direction == ZeroCrossingDirection::Both && (positive || negative)))
            {
                crossings.push_back(static_cast<int>(index));
            }
        }

        return crossings;
    }

    const auto threshold = peakAbs * options.hysteresisRatio;
    enum class State
    {
        Idle,
        Negative,
        Positive
    };

    auto state = State::Idle;
    for (size_t index = 0; index < input.size(); ++index)
    {
        if (index % kCancellationPollSamples == 0U && cancellationRequested(cancelRequested))
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto sample = input[index];
        if (state == State::Idle)
        {
            if (sample < -threshold)
            {
                state = State::Negative;
            }
            else if (sample > threshold)
            {
                state = State::Positive;
            }
            continue;
        }

        if (state == State::Negative && sample > threshold)
        {
            if (options.direction != ZeroCrossingDirection::Negative)
            {
                crossings.push_back(static_cast<int>(index));
            }
            state = State::Positive;
        }
        else if (state == State::Positive && sample < -threshold)
        {
            if (options.direction != ZeroCrossingDirection::Positive)
            {
                crossings.push_back(static_cast<int>(index));
            }
            state = State::Negative;
        }
    }

    return crossings;
}

}
