// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/export_operation.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <thread>
#include <unordered_map>

#include "core/constants.h"
#include "core/numeric_utils.h"
#include "core/storage_utils.h"
#include "io/audio_file_loader.h"
#include "pipeline/progress_messages.h"
#include "pipeline/stage_constants.h"
#include "selection/selector.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui::operations {
namespace progress_messages = ::david303ttl::wfcTTL::pipeline::progress_messages;
namespace {

[[nodiscard]] std::optional<std::string> loadLibraryCycle(const LibraryCycleSource &source, CycleSourceItem &item)
{
    const auto describe = [&source](const char *problem) {
        return "Library cycle " + source.key + " " + problem + ": " + core::storage::pathToUtf8(source.wavPath);
    };

    std::error_code ec;
    if (!std::filesystem::exists(source.wavPath, ec))
    {
        return describe("is missing its WAV");
    }

    io::AudioFileLoader loader;
    const auto decoded = loader.load(source.wavPath, io::DecodePolicy::libraryCapped());
    if (!decoded)
    {
        return describe("could not be decoded");
    }
    auto mono = decoded.value().getMono();
    if (!mono || mono.value().empty())
    {
        return describe("could not be decoded");
    }
    if (static_cast<std::int64_t>(mono.value().size()) != source.sourceEndSample - source.sourceStartSample)
    {
        return describe("has a WAV whose length differs from its stored span");
    }

    item.cycleId = source.cycleId;
    item.stableKey = source.key;
    item.libraryKey = source.key;
    item.sourcePath = source.sourceFile;
    item.sourceStartSample = source.sourceStartSample;
    item.sourceEndSample = source.sourceEndSample;
    item.sampleRate = decoded.value().sampleRate();
    item.features = source.features;
    item.samples = std::move(mono.value());
    return std::nullopt;
}

}

ExportOperation::ExportOperation(Context context)
    : context_(std::move(context))
{
}

void ExportOperation::setContext(Context context)
{
    context_ = std::move(context);
}

bool ExportOperation::canExecute(
    const RuntimeSettingsSnapshot&,
    const WorkflowModel* workflow) const
{
    if (context_.targetCount <= 0 || context_.frameLength <= 0 || context_.chainMultiplier <= 0 ||
        context_.exportFolder.empty() || context_.exportId.empty())
    {
        return false;
    }
    if (context_.cycleSource.items.empty() && context_.libraryCycles.empty())
    {
        return false;
    }

    if (workflow)
    {
        const auto targetCount = workflow->selectionSettings().targetCount;
        if (!core::constants::isSupportedExportFrameCount(targetCount)) {
            return false;
        }
        if (static_cast<int>(workflow->chainCycleIds().size()) < targetCount) {
            return false;
        }
    }

    return true;
}

void ExportOperation::start()
{
    if (!beginRun())
    {
        return;
    }

    auto self = shared_from_this();
    std::thread([self]() { self->runWorker(); }).detach();
}

void ExportOperation::requestCancel()
{
    OperationBase::requestCancel();
    cancelToken_.cancel();
}

bool ExportOperation::shouldCancel() const
{
    const auto localCancel = isCancellationRequested();
    const auto externalCancel = context_.externalCancelRequested && context_.externalCancelRequested();
    const auto tokenCancel = cancelToken_.isCancelled();
    return localCancel || externalCancel || tokenCancel;
}

void ExportOperation::runWorker()
{
    const auto exportStageStartedAt = std::chrono::steady_clock::now();
    ExportOperationResult result;

    auto sourceItems = context_.cycleSource.items;
    if (const auto refreshError = refreshCycleFeatures(sourceItems, context_.settingsSnapshot.detection,
                                                       [this]() { return shouldCancel(); });
        refreshError.has_value())
    {
        if (refreshError->code == core::ErrorCode::OperationCancelled)
        {
            cancelToken_.cancel();
            result.cancelled = true;
        }
        else
        {
            result.error = refreshError->code;
            result.errorDetail = refreshError->message;
        }
    }

    const auto analysisItemCount = sourceItems.size();
    for (const auto &libraryCycle : context_.libraryCycles)
    {
        if (result.cancelled || result.error.has_value())
        {
            break;
        }
        if (shouldCancel())
        {
            cancelToken_.cancel();
            result.cancelled = true;
            break;
        }
        CycleSourceItem item;
        if (auto problem = loadLibraryCycle(libraryCycle, item); problem.has_value())
        {
            result.error = core::ErrorCode::FileNotFound;
            result.errorDetail = std::move(*problem);
            break;
        }
        sourceItems.push_back(std::move(item));
    }

    auto appendCycleBySourceIndex = [&sourceItems](const int sourceIndex, std::vector<exporting::CycleInput> &cycles) -> bool {
        if (sourceIndex < 0 || static_cast<size_t>(sourceIndex) >= sourceItems.size())
        {
            return false;
        }

        const auto &item = sourceItems[static_cast<size_t>(sourceIndex)];
        if (item.samples.empty())
        {
            return false;
        }

        exporting::CycleInput cycle;
        cycle.cycleId = item.cycleId;
        cycle.libraryKey = item.libraryKey;
        cycle.sourceFile = item.sourcePath;
        if (item.sourceStartSample < core::constants::kCycleBoundaryOrigin ||
            item.sourceEndSample <= item.sourceStartSample ||
            item.sourceEndSample - item.sourceStartSample != static_cast<std::int64_t>(item.samples.size()))
        {
            return false;
        }
        cycle.sourceStartSample = item.sourceStartSample;
        cycle.sourceEndSample = item.sourceEndSample;
        cycle.features = item.features;
        cycle.samples = item.samples;
        cycles.push_back(std::move(cycle));
        return true;
    };

    std::vector<exporting::CycleInput> exportCycles;
    const auto expectedTotal = context_.targetCount * context_.chainMultiplier;
    exportCycles.reserve(static_cast<size_t>(expectedTotal));
    std::vector<bool> used(sourceItems.size(), false);
    std::unordered_map<std::string, int> sourceIndexByChainRef;
    sourceIndexByChainRef.reserve(sourceItems.size());
    for (size_t sourceIndex = 0; sourceIndex < sourceItems.size(); ++sourceIndex)
    {
        sourceIndexByChainRef.try_emplace(sourceItems[sourceIndex].stableKey, static_cast<int>(sourceIndex));
    }

    if (!result.cancelled && shouldCancel())
    {
        cancelToken_.cancel();
        result.cancelled = true;
    }

    const auto directLabelLimit = std::min(static_cast<int>(context_.chainLabels.size()), expectedTotal);
    for (int labelIndex = 0; labelIndex < directLabelLimit; ++labelIndex)
    {
        const auto &label = context_.chainLabels[static_cast<size_t>(labelIndex)];
        if (result.cancelled || result.error.has_value())
        {
            break;
        }
        if (shouldCancel())
        {
            cancelToken_.cancel();
            result.cancelled = true;
            break;
        }

        const auto sourceIndexIt = sourceIndexByChainRef.find(label);
        if (sourceIndexIt == sourceIndexByChainRef.end())
        {
            result.error = core::ErrorCode::InternalRuntimeError;
            result.errorDetail = "Chain entry " + label + " is not in the current analysis or the library.";
            break;
        }
        const auto sourceIndex = sourceIndexIt->second;
        if (!appendCycleBySourceIndex(sourceIndex, exportCycles))
        {
            result.error = core::ErrorCode::InternalRuntimeError;
            break;
        }

        if (sourceIndex >= 0 && static_cast<size_t>(sourceIndex) < used.size())
        {
            used[static_cast<size_t>(sourceIndex)] = true;
        }
    }

    if (!result.cancelled && !result.error.has_value())
    {
        const auto additionalNeeded = expectedTotal - static_cast<int>(exportCycles.size());
        if (additionalNeeded > 0)
        {
            std::vector<selection::Candidate> remainingCandidates;
            remainingCandidates.reserve(sourceItems.size());
            for (size_t sourceIndex = 0; sourceIndex < analysisItemCount; ++sourceIndex)
            {
                if (shouldCancel())
                {
                    cancelToken_.cancel();
                    result.cancelled = true;
                    break;
                }
                if (sourceItems[sourceIndex].excluded || (sourceIndex < used.size() && used[sourceIndex]))
                {
                    continue;
                }

                remainingCandidates.push_back(
                    makeSelectionCandidate(sourceItems[sourceIndex], static_cast<int>(sourceIndex)));
            }

            if (!result.cancelled)
            {
                auto config = context_.settingsSnapshot.toSelectorConfig();
                config.targetCount = additionalNeeded;
                config.chainMultiplier = core::constants::kDefaultChainMultiplier;

                selection::Selector selector;
                const auto selected =
                    selector.run(remainingCandidates, config, [this]() { return shouldCancel(); });
                if (!selected && selected.error().code == core::ErrorCode::OperationCancelled)
                {
                    cancelToken_.cancel();
                    result.cancelled = true;
                }
                else if (!selected)
                {
                    result.error = selected.error().code;
                    result.errorDetail = selected.error().message;
                }
                else if (selected.value().underfilledExportBlocked ||
                         static_cast<int>(selected.value().selectedIndices.size()) < additionalNeeded)
                {
                    result.error = core::ErrorCode::UnderfilledSelectionExportBlocked;
                }
                else
                {
                    for (const auto selectedIndex : selected.value().selectedIndices)
                    {
                        if (shouldCancel())
                        {
                            cancelToken_.cancel();
                            result.cancelled = true;
                            break;
                        }
                        if (!appendCycleBySourceIndex(selectedIndex, exportCycles))
                        {
                            result.error = core::ErrorCode::InternalRuntimeError;
                            break;
                        }
                    }
                }
            }
        }
    }

    if (!result.cancelled && !result.error.has_value())
    {
        auto packaging = context_.settingsSnapshot.toPackagerConfig(context_.exportFolder, context_.exportId);
        packaging.targetCount = context_.targetCount;
        packaging.chainMultiplier = context_.chainMultiplier;
        packaging.frameLength = context_.frameLength;
        packaging.workingRegion = context_.workingRegion;

        exporting::Packager packager;
        if (context_.onProgress)
        {
            constexpr float progress = core::constants::kPipelineProgressAnalyzeWeight +
                                       core::constants::kPipelineProgressSelectWeight +
                                       (core::constants::kPipelineProgressExportWeight * 0.5f);
            context_.onProgress(context_.runToken, pipeline::kStageExport, progress,
                                progress_messages::text(progress_messages::MessageKey::ExportCommitStarted), 0.0);
        }
        const auto packaged = packager.run(exportCycles, packaging, cancelToken_);
        if (!packaged)
        {
            result.error = packaged.error().code;
            result.errorDetail = packaged.error().message;
        }
        else
        {
            result.success = true;
            result.exportedDir = packaged.value().exportDir;
            result.partialSuccess = packaged.value().partialSuccess;
            result.partialSummary = packaged.value().partialSummary;
            if (context_.onProgress)
            {
                const auto exportElapsed =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - exportStageStartedAt)
                        .count();
                context_.onProgress(context_.runToken, pipeline::kStageExport,
                                    core::constants::kPipelineProgressAnalyzeWeight +
                                        core::constants::kPipelineProgressSelectWeight +
                                        core::constants::kPipelineProgressExportWeight,
                                    progress_messages::text(progress_messages::MessageKey::ExportCommitted),
                                    exportElapsed);
            }
        }
    }

    if (context_.onComplete)
    {
        context_.onComplete(std::move(result));
    }
}

}
