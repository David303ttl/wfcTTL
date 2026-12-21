// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/analyze_operation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "core/constants.h"
#include "core/diagnostic_log.h"
#include "detection/detector.h"
#include "dsp/loop_conditioning.h"
#include "io/audio_file_loader.h"
#include "pipeline/command_context.h"
#include "pipeline/progress_messages.h"
#include "pipeline/stage_constants.h"
#include "ui/helpers/path_helpers.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui::operations {
namespace progress_messages = ::david303ttl::wfcTTL::pipeline::progress_messages;
namespace {
constexpr char kLogComponent[] = "analyze";
}

core::Result<io::DecodeWindow>
detail::buildAnalyzeDecodeWindow(const std::filesystem::path& sourcePath, const std::optional<pipeline::AnalysisWindow>& window,
                                 const int processingSampleRate)
{
    if (!core::constants::isSupportedSampleRate(processingSampleRate))
    {
        return core::makeError(core::ErrorCode::InvalidArgument);
    }
    if (!window.has_value())
    {
        return io::DecodePolicy::importFullFile(processingSampleRate);
    }
    if (window->endSample <= window->startSample || window->startSample < 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }
    if (sourcePath.empty())
    {
        return core::makeError(core::ErrorCode::FileNotFound);
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const juce::File inputFile = helpers::juceFileFromPath(sourcePath);
    if (!inputFile.existsAsFile())
    {
        return core::makeError(core::ErrorCode::FileNotFound);
    }

    auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(inputFile));
    if (!reader)
    {
        return core::makeError(core::ErrorCode::UnsupportedFormat);
    }
    if (reader->sampleRate <= 0.0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }
    const auto workingSampleRate = static_cast<long double>(processingSampleRate);
    const auto startSeconds = static_cast<long double>(window->startSample) / workingSampleRate;
    const auto durationSeconds =
        static_cast<long double>(window->endSample - window->startSample) / workingSampleRate;
    const auto sourceStartSample = std::max<int64_t>(
        0, static_cast<int64_t>(std::llround(startSeconds * static_cast<long double>(reader->sampleRate))));

    return io::DecodeWindow{sourceStartSample, static_cast<double>(durationSeconds), processingSampleRate};
}

AnalyzeOperation::AnalyzeOperation(Context context)
    : context_(std::move(context))
{
}

void AnalyzeOperation::setContext(Context context)
{
    context_ = std::move(context);
}

bool AnalyzeOperation::canExecute(
    const RuntimeSettingsSnapshot&,
    const WorkflowModel* workflow) const
{
    if (context_.sourcePath.empty()) {
        return false;
    }
    
    if (workflow) {
        if (workflow->activeSource().empty()) {
            return false;
        }
    }

    return true;
}

void AnalyzeOperation::start()
{
    if (!beginRun())
    {
        return;
    }

    auto self = shared_from_this();
    std::thread([self]() { self->runWorker(); }).detach();
}

bool AnalyzeOperation::shouldCancel() const
{
    const auto localCancel = isCancellationRequested();
    const auto externalCancel = context_.externalCancelRequested && context_.externalCancelRequested();
    return localCancel || externalCancel;
}

void AnalyzeOperation::filterResults(AnalyzeOperationResult &result) const
{
    const auto &cache = *result.cache;
    const auto &settings = context_.settingsSnapshot.selection;
    const auto filter = settings.strategy == selection::Strategy::ThresholdUnique &&
                        settings.similarityLimit < core::constants::kSelectionRangeMax;
    selection::UniqueShapes unique(settings.similarityLimit);
    const std::function<bool()> cancelled = [this] { return shouldCancel(); };
    for (size_t index = 0; index < cache.detection.cycles.size() && !shouldCancel(); ++index)
    {
        const auto &cycle = cache.detection.cycles[index];
        if (!filter || unique.accept(dsp::extractLoop(*cache.overview->samples(), cycle.startSample, cycle.endSample), cancelled))
        {
            result.visibleIndices.push_back(index);
        }
    }
    result.cancelled = shouldCancel();
    result.success = !result.cancelled;
}

void AnalyzeOperation::runWorker()
{
    AnalyzeOperationResult result;
    const auto &cached = context_.cachedDetection;
    const auto &window = context_.analysisWindow;
    const auto end = window ? std::optional{window->endSample} : std::nullopt;
    if (cached && cached->sourcePath == context_.sourcePath &&
        cached->input.sampleRate() == context_.processingSampleRate &&
        cached->sourceStartSample == (window ? window->startSample : 0) && cached->regionEndSample == end &&
        cached->detectorSettings == context_.settingsSnapshot.detection)
    {
        result.cache = cached;
        filterResults(result);
        if (context_.onComplete)
        {
            context_.onComplete(std::move(result));
        }
        return;
    }
    io::AudioFileLoader loader;
    const auto decodeStartedAt = std::chrono::steady_clock::now();
    const auto decodeWindow =
        detail::buildAnalyzeDecodeWindow(context_.sourcePath, context_.analysisWindow, context_.processingSampleRate);
    if (!decodeWindow)
    {
        result.error = decodeWindow.error().code;
    }
    auto decodeResult = result.error.has_value()
                            ? core::makeError(*result.error)
                            : loader.load(context_.sourcePath, decodeWindow.value());

    if (!decodeResult)
    {
        core::diagnostics::write(core::diagnostics::Level::Error, kLogComponent,
                                 "decode failed error=" + std::string(core::toString(decodeResult.error().code)) +
                                     " source=" + core::diagnostics::pathLabel(context_.sourcePath));
        result.error = decodeResult.error().code;
    }
    else if (shouldCancel())
    {
        result.cancelled = true;
    }
    else
    {
        auto &analyzeInput = decodeResult.value();

        if (context_.onProgress)
        {
            const auto decodeElapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - decodeStartedAt).count();
            context_.onProgress(context_.runToken, pipeline::kStageAnalyze,
                                core::constants::kPipelineProgressAnalyzeDecodeWeight,
                                progress_messages::text(progress_messages::MessageKey::DecodeCompleted),
                                decodeElapsed);
            context_.onProgress(context_.runToken, pipeline::kStageAnalyze,
                                core::constants::kPipelineProgressAnalyzeStartWeight,
                                progress_messages::text(progress_messages::MessageKey::AnalyzeStarted), 0.0);
        }

        const auto analyzeStartedAt = std::chrono::steady_clock::now();
        detection::Detector detector;
        detection::ValidationDiagnostics diagnostics;
        auto detectionResult = detector.run(analyzeInput, context_.settingsSnapshot.detection.mode,
                                            context_.settingsSnapshot.toDetectorConfig(analyzeInput.sampleRate()), &diagnostics);
        if (shouldCancel())
        {
            result.cancelled = true;
        }
        else if (!detectionResult)
        {
            if (detectionResult.error().code == core::ErrorCode::NotEnoughCyclesAfterDetection)
            {
                const auto config = context_.settingsSnapshot.toDetectorConfig(analyzeInput.sampleRate());
                result.errorDetail =
                    detection::formatNotEnoughCyclesDiagnostic(diagnostics, config, analyzeInput.sampleRate());
                core::diagnostics::write(core::diagnostics::Level::Warning, kLogComponent, result.errorDetail);
                core::diagnostics::write(core::diagnostics::Level::Warning, kLogComponent,
                                         "detector validation diagnostics: " +
                                             detection::formatValidationDiagnostics(diagnostics));
            }
            result.error = detectionResult.error().code;
        }
        else
        {
            auto mono = analyzeInput.getMono();
            if (!mono)
            {
                result.error = mono.error().code;
            }
            else
            {
                auto overview = std::make_shared<const MinMaxPyramid>(
                    std::make_shared<const std::vector<float>>(std::move(mono.value())));
                AnalysisData cache{std::move(analyzeInput), std::move(overview),
                                   std::move(detectionResult.value()), context_.sourcePath};
                cache.stableCycleIds.reserve(cache.detection.cycles.size());
                for (const auto &cycle : cache.detection.cycles)
                {
                    cache.stableCycleIds.push_back(
                        WorkflowChainManager::makeCycleLabel(cycle.index + core::constants::kDefaultCycleIdOffset));
                }
                if (context_.analysisWindow.has_value())
                {
                    cache.sourceStartSample = context_.analysisWindow->startSample;
                }
                cache.detectorSettings = context_.settingsSnapshot.detection;
                cache.regionEndSample = end;
                result.cache = std::make_shared<AnalysisData>(std::move(cache));
                filterResults(result);
                if (context_.onProgress)
                {
                    const auto analyzeElapsed = std::chrono::duration<double, std::milli>(
                                                    std::chrono::steady_clock::now() - analyzeStartedAt)
                                                    .count();
                    context_.onProgress(context_.runToken, pipeline::kStageAnalyze,
                                        core::constants::kPipelineProgressAnalyzeWeight,
                                        progress_messages::text(
                                            progress_messages::MessageKey::AnalyzeCompleted),
                                        analyzeElapsed);
                }
            }
        }
    }

    if (context_.onComplete)
    {
        context_.onComplete(std::move(result));
    }
}

}
