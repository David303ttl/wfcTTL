// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/save_cycles_operation.h"

#include <chrono>
#include <thread>
#include <utility>

#include "core/constants.h"
#include "core/storage_utils.h"
#include "pipeline/library/collections.h"
#include "pipeline/progress_messages.h"
#include "pipeline/stage_constants.h"

namespace david303ttl::wfcTTL::ui::operations {

namespace progress_messages = ::david303ttl::wfcTTL::pipeline::progress_messages;

SaveCyclesOperation::SaveCyclesOperation(Context context) : context_(std::move(context)) {}

void SaveCyclesOperation::setContext(Context context)
{
    context_ = std::move(context);
}

bool SaveCyclesOperation::canExecute(const RuntimeSettingsSnapshot &,
                                     const WorkflowModel *) const
{
    return !context_.libraryFolder.empty() && pipeline::library::isValidGroupId(context_.groupId) &&
           ((!context_.cycleSource.items.empty() && context_.sampleRate > 0) ||
            (!context_.entries.empty() && !context_.collectionName.empty()));
}

void SaveCyclesOperation::start()
{
    if (!beginRun())
    {
        return;
    }

    auto self = shared_from_this();
    std::thread([self]() { self->runWorker(); }).detach();
}

void SaveCyclesOperation::requestCancel()
{
    OperationBase::requestCancel();
    cancelToken_.cancel();
}

bool SaveCyclesOperation::shouldCancel() const
{
    const auto externalCancel = context_.externalCancelRequested && context_.externalCancelRequested();
    return isCancellationRequested() || externalCancel || cancelToken_.isCancelled();
}

void SaveCyclesOperation::runWorker()
{
    const auto startedAt = std::chrono::steady_clock::now();
    SaveCyclesOperationResult result;

    auto items = std::move(context_.cycleSource.items);
    const auto refreshError = refreshCycleFeatures(items, context_.detection, [this]() { return shouldCancel(); });
    if (refreshError.has_value())
    {
        result.cancelled = refreshError->code == core::ErrorCode::OperationCancelled;
        if (!result.cancelled)
        {
            result.error = refreshError->code;
            result.errorDetail = refreshError->message;
        }
    }
    else
    {
        pipeline::library::SaveCyclesRequest request;
        request.libraryRoot = context_.libraryFolder;
        request.groupId = context_.groupId;
        request.collectionName = context_.collectionName;
        request.sourceFile = core::storage::pathToUtf8(context_.sourceFile);
        request.sampleRate = context_.sampleRate;
        request.cycles.reserve(items.size());
        for (auto &item : items)
        {
            pipeline::library::CycleToSave cycle;
            cycle.cycleId = item.cycleId;
            cycle.sourceStartSample = item.sourceStartSample;
            cycle.sourceEndSample = item.sourceEndSample;
            cycle.spectralCentroidHz = item.features.spectralCentroidHz;
            cycle.f0Hz = item.features.f0Hz;
            cycle.rms = item.features.rms;
            cycle.samples = std::move(item.samples);
            request.cycles.push_back(std::move(cycle));
        }

        if (context_.onProgress)
        {
            context_.onProgress(context_.runToken, pipeline::kStageSave, core::constants::kProgressMin,
                                progress_messages::text(progress_messages::MessageKey::SaveCyclesStarted), 0.0);
        }

        if (shouldCancel())
        {
            cancelToken_.cancel();
        }
        auto saved = context_.entries.empty()
                         ? pipeline::library::saveCycles(request, cancelToken_)
                         : pipeline::library::saveCollection(request.libraryRoot, request.groupId,
                                                             request.collectionName, context_.entries, cancelToken_);
        if (!saved)
        {
            result.cancelled = saved.error().code == core::ErrorCode::OperationCancelled;
            if (!result.cancelled)
            {
                result.error = saved.error().code;
                result.errorDetail = std::string("Saving to ") + core::storage::pathToUtf8(context_.libraryFolder) +
                                     " failed: " + saved.error().message;
            }
        }
        else
        {
            result.success = true;
            result.table = std::move(saved.value().table);
            result.savedCount = saved.value().savedCount;
            result.unchangedCount = saved.value().unchangedCount;
            if (context_.onProgress)
            {
                const auto elapsedMs =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startedAt).count();
                context_.onProgress(context_.runToken, pipeline::kStageSave, core::constants::kProgressMax,
                                    progress_messages::text(progress_messages::MessageKey::SaveCyclesCommitted),
                                    elapsedMs);
            }
        }
    }

    if (context_.onComplete)
    {
        context_.onComplete(std::move(result));
    }
}

}
