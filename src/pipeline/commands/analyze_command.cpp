// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/commands/analyze_command.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "core/constants.h"

namespace david303ttl::wfcTTL::pipeline {

namespace {

[[nodiscard]] std::optional<AnalysisWindow> clampAnalysisWindow(const std::optional<AnalysisWindow> &window,
                                                                const int totalFrames) noexcept
{
    if (!window.has_value() || totalFrames <= 0)
    {
        return std::nullopt;
    }
    if (window->endSample <= window->startSample)
    {
        return std::nullopt;
    }

    auto clamped = *window;
    const auto maxFrame = static_cast<int64_t>(totalFrames);
    clamped.startSample = std::clamp(clamped.startSample, int64_t{0}, std::max(int64_t{0}, maxFrame - 1));
    clamped.endSample = std::clamp(clamped.endSample, clamped.startSample + 1, maxFrame);
    if (clamped.endSample <= clamped.startSample)
    {
        return std::nullopt;
    }
    return clamped;
}

[[nodiscard]] core::Result<core::AudioBuffer> sliceAudio(const core::AudioBuffer &input,
                                                         const std::optional<AnalysisWindow> &window,
                                                         const std::function<bool()> &cancelRequested)
{
    if (!window.has_value())
    {
        return input;
    }
    const auto clamped = clampAnalysisWindow(window, input.numFrames());
    if (!clamped.has_value())
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    const auto start = static_cast<int>(clamped->startSample);
    const auto end = static_cast<int>(clamped->endSample);
    const auto frameCount = end - start;
    if (frameCount <= 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    std::vector<float> slicedSamples;
    slicedSamples.reserve(static_cast<size_t>(input.numChannels() * frameCount));
    for (int channel = 0; channel < input.numChannels(); ++channel)
    {
        if (cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }
        const auto channelData = input.channel(channel);
        if (channelData.empty() || end > static_cast<int>(channelData.size()))
        {
            return core::makeError(core::ErrorCode::InvalidAudio);
        }
        constexpr int kCopyChunkFrames = 65536;
        for (int offset = start; offset < end;)
        {
            if (cancelRequested && cancelRequested())
            {
                return core::makeError(core::ErrorCode::OperationCancelled);
            }
            const auto chunkEnd = offset + std::min(kCopyChunkFrames, end - offset);
            slicedSamples.insert(slicedSamples.end(), channelData.begin() + offset, channelData.begin() + chunkEnd);
            offset = chunkEnd;
        }
    }

    return core::AudioBuffer::create(std::move(slicedSamples), input.sampleRate(), input.numChannels(), frameCount);
}

}

core::Result<CommandResult> AnalyzeCommand::execute(CommandContext &context)
{
    const auto startedAt = std::chrono::steady_clock::now();
    const auto cancelRequested = [&context]() {
        return context.cancelToken != nullptr && context.cancelToken->isCancelled();
    };

    if (cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    if (!context.input.has_value())
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }

    std::optional<core::AudioBuffer> boundedInput;
    const core::AudioBuffer *analysisInput = &*context.input;
    if (context.analysisWindow.has_value())
    {
        auto sliced = sliceAudio(*context.input, context.analysisWindow, cancelRequested);
        if (!sliced)
        {
            return sliced.error();
        }
        boundedInput = std::move(sliced.value());
        analysisInput = &*boundedInput;
    }

    const auto scan = scanner_.scan(*analysisInput, context.sourcePath);
    if (!scan)
    {
        return scan.error();
    }
    if (cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    auto mono = analysisInput->getMono(cancelRequested);
    if (!mono)
    {
        return mono.error();
    }
    if (cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    context.monoBuffer = std::move(mono.value());
    const auto detection = detector_.run(*analysisInput, context.detectionMode, context.detectionConfig,
                                         nullptr, cancelRequested);
    if (!detection)
    {
        return detection.error();
    }

    context.detectionResult = detection.value();

    CommandResult result;
    result.success = true;
    result.elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startedAt).count();
    return result;
}

ValidationResult AnalyzeCommand::validate(const CommandContext &context) const
{
    ValidationResult result;
    if (!context.input.has_value() || context.input->numFrames() <= 0 || context.input->numChannels() <= 0)
    {
        result.addError("input", "Audio input is missing or empty.");
    }
    if (context.analysisWindow.has_value() && context.analysisWindow->endSample <= context.analysisWindow->startSample)
    {
        result.addError("analysisWindow", "Analysis window must end after it starts.");
    }
    return result;
}

float AnalyzeCommand::progressWeight() const noexcept
{
    return core::constants::kPipelineProgressAnalyzeWeight;
}

}
