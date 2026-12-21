// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/reextract_operation.h"

#include <thread>

#include "detection/detector.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui::operations {

ReextractOperation::ReextractOperation(Context context)
    : context_(std::move(context))
{
}

void ReextractOperation::setContext(Context context)
{
    context_ = std::move(context);
}

bool ReextractOperation::canExecute(
    const RuntimeSettingsSnapshot&,
    const WorkflowModel* workflow) const
{
    if (context_.candidates.empty()) {
        return false;
    }
    
    if (workflow) {
        if (workflow->activeSource().empty()) {
            return false;
        }
        
        if (!workflow->hasDetectionResults()) {
            return false;
        }
    }

    return true;
}

void ReextractOperation::start()
{
    if (!beginRun())
    {
        return;
    }

    auto self = shared_from_this();
    std::thread([self]() { self->runWorker(); }).detach();
}

bool ReextractOperation::shouldCancel() const
{
    const auto localCancel = isCancellationRequested();
    const auto externalCancel = context_.externalCancelRequested && context_.externalCancelRequested();
    return localCancel || externalCancel;
}

void ReextractOperation::runWorker()
{
    ReextractOperationResult result;
    if (shouldCancel())
    {
        result.cancelled = true;
    }
    else if (!context_.cache.has_value())
    {
        result.error = core::ErrorCode::InternalRuntimeError;
    }
    else
    {
        const auto &cache = *context_.cache;
        detection::Detector detector;
        detection::ValidationDiagnostics diagnostics;
        std::vector<detection::CycleSpan> spans;
        spans.reserve(context_.candidates.size());
        for (const auto &candidate : context_.candidates)
        {
            spans.push_back({candidate.startSample, candidate.endSample});
        }
        auto rebuilt = detector.rebuildFromSpans(cache.input, context_.settingsSnapshot.detection.mode,
                                                       context_.settingsSnapshot.toDetectorConfig(cache.input.sampleRate()), spans,
                                                       &diagnostics);

        if (shouldCancel())
        {
            result.cancelled = true;
        }
        else if (!rebuilt)
        {
            result.error = rebuilt.error().code;
            result.errorDetail = std::string(core::toString(rebuilt.error().code));
        }
        else
        {
            result.success = true;
            AnalysisData updated{cache.input, cache.overview, std::move(rebuilt.value()), cache.sourcePath};
            updated.sourceStartSample = cache.sourceStartSample;
            updated.regionEndSample = cache.regionEndSample;
            updated.stableCycleIds.reserve(context_.candidates.size());
            for (const auto &candidate : context_.candidates)
            {
                updated.stableCycleIds.push_back(candidate.cycleId);
            }
            result.updatedCache = std::move(updated);
        }
    }

    if (context_.onComplete)
    {
        context_.onComplete(std::move(result));
    }
}

}
