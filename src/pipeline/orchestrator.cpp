// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/orchestrator.h"

#include <algorithm>
#include <future>
#include <sstream>

#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "io/report_writer.h"
#include "pipeline/command_utils.h"
#include "pipeline/commands/analyze_command.h"
#include "pipeline/commands/package_command.h"
#include "pipeline/commands/select_command.h"
#include "pipeline/progress_messages.h"
#include "pipeline/progress_reporter.h"
#include "pipeline/stage_constants.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline {
namespace progress_message_catalog = ::david303ttl::wfcTTL::pipeline::progress_messages;
namespace {
namespace constants = ::david303ttl::wfcTTL::core::constants;

constexpr double kNoElapsedMs = 0.0;
constexpr char kPipelineReportWarning[] = "pipeline_report.json write failed";
constexpr char kInvalidSettingsMessage[] = "Pipeline settings or input are invalid.";
constexpr char kTerminalCompleted[] = "completed";
constexpr char kTerminalCancelled[] = "cancelled";
constexpr char kTerminalFailed[] = "failed";

[[nodiscard]] std::string stageRunId(const PipelineConfig &config)
{
    std::ostringstream stream;
    stream << config.sessionId << '_' << config.packagingConfig.exportId << '_' << config.runSeed;
    return stream.str();
}

[[nodiscard]] uint64_t fnv1a64(const std::string_view text) noexcept
{
    auto hash = constants::kFnvOffsetBasis;
    for (const auto c : text)
    {
        hash ^= static_cast<uint64_t>(static_cast<unsigned char>(c));
        hash *= constants::kFnvPrime;
    }
    return hash;
}

[[nodiscard]] uint64_t hash64(const uint64_t seed, const std::string_view stage) noexcept
{
    auto x = seed ^ fnv1a64(stage);
    x ^= x >> constants::kHashMixShiftBits;
    x *= constants::kHashMixConstantA;
    x ^= x >> constants::kHashMixShiftBits;
    x *= constants::kHashMixConstantB;
    x ^= x >> constants::kHashMixShiftBits;
    return x;
}

class CallbackProgressReporter : public ProgressReporter
{
  public:
    CallbackProgressReporter(const std::string &runIdIn, const std::string &sessionIdIn, const std::string &exportIdIn,
                             std::function<void(const PipelineProgress &)> emitIn)
        : runId(runIdIn), sessionId(sessionIdIn), exportId(exportIdIn), emitFn(std::move(emitIn))
    {
    }

    void onStageStarted(const std::string_view stageName, const float normalizedProgress,
                        const std::string_view message) override
    {
        emit(stageName, normalizedProgress, message, std::nullopt, kNoElapsedMs);
    }

    void onProgress(const std::string_view stageName, const float normalizedProgress,
                    const std::string_view message) override
    {
        emit(stageName, normalizedProgress, message, std::nullopt, kNoElapsedMs);
    }

    void onStageCompleted(const std::string_view stageName, const float normalizedProgress,
                          const std::string_view message, const double stageElapsedMs) override
    {
        emit(stageName, normalizedProgress, message, std::nullopt, stageElapsedMs);
    }

    void onError(const std::string_view stageName, const core::ErrorCode errorCode,
                 const std::string_view message) override
    {
        emit(stageName, constants::kProgressMin, message, errorCode, kNoElapsedMs);
    }

  private:
    void emit(const std::string_view stageName, const float normalizedProgress, const std::string_view message,
              const std::optional<core::ErrorCode> errorCode, const double stageElapsedMs)
    {
        emitFn(PipelineProgress{runId, sessionId, exportId, std::string(stageName), normalizedProgress,
                                std::string(message), errorCode, stageElapsedMs});
    }

    std::string runId;
    std::string sessionId;
    std::string exportId;
    std::function<void(const PipelineProgress &)> emitFn;
};

[[nodiscard]] std::string toString(const TerminalState state)
{
    switch (state)
    {
    case TerminalState::Completed:
        return kTerminalCompleted;
    case TerminalState::Cancelled:
        return kTerminalCancelled;
    case TerminalState::Failed:
        return kTerminalFailed;
    }
    return kTerminalFailed;
}

}

void PipelineOrchestrator::buildCommandList()
{
    commands_.clear();
    commands_.push_back(std::make_unique<AnalyzeCommand>());
    commands_.push_back(std::make_unique<SelectCommand>());
    commands_.push_back(std::make_unique<PackageCommand>());
}

core::Result<PipelineReport> PipelineOrchestrator::run(const PipelineRequest &request, ProgressCallback progressCallback)
{
    cancelToken_.reset();
    auto effectiveConfig = request.config;
    if (effectiveConfig.sessionId.empty())
    {
        effectiveConfig.sessionId = idGenerator_.nextSessionId();
    }
    if (effectiveConfig.packagingConfig.exportId.empty())
    {
        effectiveConfig.packagingConfig.exportId = idGenerator_.nextExportId();
    }
    if (!core::storage::isSafeGeneratedId(effectiveConfig.sessionId) ||
        !core::storage::isSafeGeneratedId(effectiveConfig.packagingConfig.exportId))
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }
    buildCommandList();

    std::promise<core::Result<PipelineReport>> promise;
    auto future = promise.get_future();

    std::thread worker([this, &request, effectiveConfig, progressCallback, promise = std::move(promise)]() mutable {
        PipelineReport report;
        report.runId = stageRunId(effectiveConfig);
        report.sessionId = effectiveConfig.sessionId;
        report.exportId = effectiveConfig.packagingConfig.exportId;
        report.workerThreadId = std::this_thread::get_id();
        const auto startedAt = std::chrono::steady_clock::now();
        CallbackProgressReporter reporter(
            report.runId, report.sessionId, report.exportId,
            [this, &progressCallback](const PipelineProgress &progress) { emitProgress(progress, progressCallback); });
        CommandContext context;
        context.input = request.input;
        context.sourcePath = effectiveConfig.sourceFile;
        context.detectionMode = effectiveConfig.detectionMode;
        context.detectionConfig = effectiveConfig.detectionConfig;
        context.selectionConfig = effectiveConfig.selectionConfig;
        context.packagingConfig = effectiveConfig.packagingConfig;
        context.packagingConfig.exportId = report.exportId;
        context.runSeed = effectiveConfig.runSeed;
        context.seedSelect = hash64(effectiveConfig.runSeed, core::constants::kSeedStageSelect);
        context.cancelToken = &cancelToken_;

        for (const auto &command : commands_)
        {
            const auto validation = command->validate(context);
            if (!validation.isValid)
            {
                reporter.onError(command->name(), core::ErrorCode::InvalidArgument, validation.summary());
                promise.set_value(core::Error{core::ErrorCode::InvalidArgument, kInvalidSettingsMessage});
                return;
            }
        }

        auto cumulativeProgress = 0.0f;
        for (const auto &command : commands_)
        {
            const auto stageName = std::string(command->name());
            report.stageSequence.push_back(stageName);
            reporter.onStageStarted(stageName, cumulativeProgress, stageName + " started");

            const auto stageResult = command->execute(context);
            if (!stageResult)
            {
                if (isCancelled())
                {
                    report.terminalState = TerminalState::Cancelled;
                    report.duration =
                        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                              startedAt);
                    promise.set_value(report);
                    return;
                }

                report.failureStage = stageName;
                report.failureCode = stageResult.error().code;
                report.warnings.push_back(stageName + " failed with " + std::string(core::toString(stageResult.error().code)));
                reporter.onError(stageName, stageResult.error().code,
                                 progress_message_catalog::text(
                                     progress_message_catalog::MessageKey::StageFailed));
                promise.set_value(stageResult.error());
                return;
            }

            report.stageTimings.push_back({stageName, stageResult.value().elapsedMs});
            cumulativeProgress =
                std::clamp(cumulativeProgress + command->progressWeight(), core::constants::kProgressMin, core::constants::kProgressMax);

            std::string completeMessage = stageName + " completed";
            if (stageName == kStageExport)
            {
                completeMessage = progress_message_catalog::text(
                    progress_message_catalog::MessageKey::ExportCommitted);
            }
            else if (stageName == kStageAnalyze)
            {
                completeMessage = progress_message_catalog::text(
                    progress_message_catalog::MessageKey::AnalyzeCompleted);
            }
            else if (stageName == kStageSelect)
            {
                completeMessage = progress_message_catalog::text(
                    progress_message_catalog::MessageKey::SelectionCompleted);
            }

            reporter.onStageCompleted(stageName, cumulativeProgress, completeMessage, stageResult.value().elapsedMs);

            if (stageName == kStageSelect && effectiveConfig.deterministicMode && context.detectionResult.has_value() &&
                context.selectionResult.has_value())
            {
                selection::Selector selector;
                auto rerunConfig = context.selectionConfig;
                rerunConfig.seed = static_cast<int>(context.seedSelect & constants::kSeedMask31Bit);
                const auto cancelRequested = [this]() { return isCancelled(); };
                auto candidates = makeSelectionCandidates(*context.detectionResult, context.monoBuffer, cancelRequested);
                if (!candidates)
                {
                    if (candidates.error().code == core::ErrorCode::OperationCancelled || isCancelled())
                    {
                        report.terminalState = TerminalState::Cancelled;
                        report.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - startedAt);
                        promise.set_value(report);
                        return;
                    }

                    report.failureStage = stageName;
                    report.failureCode = candidates.error().code;
                    promise.set_value(candidates.error());
                    return;
                }
                const auto rerun = selector.run(candidates.value(), rerunConfig, cancelRequested);
                if (!rerun)
                {
                    if (rerun.error().code == core::ErrorCode::OperationCancelled || isCancelled())
                    {
                        report.terminalState = TerminalState::Cancelled;
                        report.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - startedAt);
                        promise.set_value(report);
                        return;
                    }

                    report.failureStage = stageName;
                    report.failureCode = rerun.error().code;
                    promise.set_value(rerun.error());
                    return;
                }

                report.determinismVerified =
                    rerun.value().selectedIndices == context.selectionResult->selectedIndices;
            }

            if (isCancelled())
            {
                report.terminalState = TerminalState::Cancelled;
                report.duration =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startedAt);
                promise.set_value(report);
                return;
            }
        }

        if (context.detectionResult.has_value())
        {
            report.detectionResult = *context.detectionResult;
        }
        if (context.selectionResult.has_value())
        {
            report.selectionResult = *context.selectionResult;
        }
        if (context.packageResult.has_value())
        {
            report.packageResult = *context.packageResult;
        }

        report.terminalState = TerminalState::Completed;
        report.duration =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startedAt);

        if (context.packageResult.has_value())
        {
            io::ReportWriter writer;
            io::ReportData reportData;
            reportData.runId = report.runId;
            reportData.sessionId = report.sessionId;
            reportData.exportId = report.exportId;
            reportData.terminalState = toString(report.terminalState);
            reportData.determinismVerified = report.determinismVerified;
            reportData.warnings = report.warnings;
            for (const auto &timing : report.stageTimings)
            {
                reportData.stageTimings.push_back({timing.stageName, timing.elapsedMs});
            }
            const auto written = writer.write(context.packageResult->exportDir, reportData);
            if (!written)
            {
                report.warnings.push_back(kPipelineReportWarning);
            }
        }

        promise.set_value(report);
    });

    const auto result = future.get();
    worker.join();
    return result;
}

void PipelineOrchestrator::cancel() noexcept
{
    cancelToken_.cancel();
}

bool PipelineOrchestrator::isCancelled() const noexcept
{
    return cancelToken_.isCancelled();
}

void PipelineOrchestrator::emitProgress(const PipelineProgress &progress, const ProgressCallback &progressCallback)
{
    if (!progressCallback)
    {
        return;
    }

    const std::scoped_lock lock(progressMutex_);
    progressCallback(progress);
}

}
