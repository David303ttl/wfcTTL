// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/selection_operation.h"

#include <iomanip>
#include <sstream>
#include <chrono>
#include <thread>

#include "core/constants.h"
#include "pipeline/progress_messages.h"
#include "pipeline/stage_constants.h"
#include "selection/selector.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui::operations {
namespace progress_messages = ::david303ttl::wfcTTL::pipeline::progress_messages;
namespace {
[[nodiscard]] std::string describeSelection(const selection::Result &result,
                                            const selection::Config &config)
{
    std::ostringstream text;
    text << std::fixed << std::setprecision(2) << "Picked " << result.selectedIndices.size() << " cycles (seed "
         << config.seed << "), closest two " << result.closestPairSimilarity << " alike.";
    if (config.strategy != selection::Strategy::ThresholdUnique)
    {
        return text.str();
    }

    const auto limit = config.similarityLimit;
    text << " Similarity limit " << limit << '.';
    return text.str();
}
}

SelectionOperation::SelectionOperation(Context context)
    : context_(std::move(context))
{
}

void SelectionOperation::setContext(Context context)
{
    context_ = std::move(context);
}

bool SelectionOperation::canExecute(
    const RuntimeSettingsSnapshot&,
    const WorkflowModel* workflow) const
{
    if (context_.targetCount <= 0) {
        return false;
    }
    if (context_.chainMultiplier <= 0) {
        return false;
    }
    if (context_.requestedTotal <= 0) {
        return false;
    }
    
    if (workflow) {
        if (workflow->activeSource().empty()) {
            return false;
        }
        
        if (!workflow->hasDetectionResults()) {
            return false;
        }
        
        switch (context_.operation) {
            case WorkerOperation::AutoPick:
                if (context_.cycleSource.items.empty()) {
                    return false;
                }
                break;
                
            case WorkerOperation::Repick:
                if (context_.cycleSource.items.empty()) {
                    return false;
                }
                break;
                
            case WorkerOperation::GenerateChainSet:
                if (context_.cycleSource.items.empty()) {
                    return false;
                }
                break;
                
            default:
                return false;
        }
    }

    return true;
}

void SelectionOperation::start()
{
    if (!beginRun())
    {
        return;
    }

    auto self = shared_from_this();
    std::thread([self]() { self->runWorker(); }).detach();
}

bool SelectionOperation::shouldCancel() const
{
    const auto localCancel = isCancellationRequested();
    const auto externalCancel = context_.externalCancelRequested && context_.externalCancelRequested();
    return localCancel || externalCancel;
}

void SelectionOperation::runWorker()
{
    const auto selectionStartedAt = std::chrono::steady_clock::now();
    SelectionOperationResult result;

    if (shouldCancel())
    {
        result.cancelled = true;
    }
    else
    {
        auto selectionConfig = context_.settingsSnapshot.toSelectorConfig();
        selectionConfig.targetCount = context_.targetCount;
        selectionConfig.chainMultiplier = context_.chainMultiplier;
        selection::Selector selector;
        std::vector<selection::Candidate> candidates;
        candidates.reserve(context_.cycleSource.items.size());
        for (size_t sourceIndex = 0; sourceIndex < context_.cycleSource.items.size(); ++sourceIndex)
        {
            if (shouldCancel())
            {
                result.cancelled = true;
                break;
            }

            const auto &item = context_.cycleSource.items[sourceIndex];
            if (item.excluded)
            {
                continue;
            }
            auto candidate = makeSelectionCandidate(item, static_cast<int>(sourceIndex));
            if (item.featuresNeedRefresh)
            {
                const auto refreshed = detection::analyzeCycleFeatures(
                    item.samples, item.sampleRate, context_.settingsSnapshot.toDetectorConfig(item.sampleRate));
                if (!refreshed)
                {
                    result.error = refreshed.error().code;
                    result.errorDetail = refreshed.error().message;
                    break;
                }

                candidate.spectralCentroidHz = refreshed.value().spectralCentroidHz;
                candidate.f0Hz = refreshed.value().estimatedF0Hz;
                candidate.oddEvenRatio = refreshed.value().oddEvenRatio;
                candidate.confidence = refreshed.value().confidence;
            }
            candidates.push_back(std::move(candidate));
        }

        if (result.cancelled || shouldCancel())
        {
            result.cancelled = true;
        }
        else if (!result.error.has_value())
        {
            const auto selected = selector.run(candidates, selectionConfig, [this]() { return shouldCancel(); });
            if (shouldCancel())
            {
                result.cancelled = true;
            }
            else if (!selected)
            {
                result.error = selected.error().code;
                result.errorDetail = selected.error().message;
            }
            else
            {
                std::vector<int> cycleIds;
                cycleIds.reserve(selected.value().selectedIndices.size());
                for (const auto sourceIndex : selected.value().selectedIndices)
                {
                    if (sourceIndex < 0 || static_cast<size_t>(sourceIndex) >= context_.cycleSource.items.size())
                    {
                        result.error = core::ErrorCode::InternalRuntimeError;
                        break;
                    }
                    cycleIds.push_back(context_.cycleSource.items[static_cast<size_t>(sourceIndex)].cycleId);
                }
                if (!result.error.has_value())
                {
                    result.selectedCycleIds = std::move(cycleIds);
                    const auto count = static_cast<int>(result.selectedCycleIds->size());
                    if (selected.value().underfilledExportBlocked || count < context_.requestedTotal)
                    {
                        result.error = core::ErrorCode::UnderfilledSelectionExportBlocked;
                        std::ostringstream message;
                        message << "Picked " << count << " of " << context_.requestedTotal;
                        if (selectionConfig.strategy == selection::Strategy::ThresholdUnique)
                        {
                            message << " at similarity limit " << std::fixed << std::setprecision(2)
                                    << selectionConfig.similarityLimit << ". Raise the limit or lower the target.";
                        }
                        else
                        {
                            message << ". Lower the target or broaden the candidate filters.";
                        }
                        result.errorDetail = message.str();
                    }
                    else
                    {
                        result.summary = describeSelection(selected.value(), selectionConfig);
                        result.success = true;
                    }
                    if (result.success && context_.onProgress)
                    {
                        const auto selectionElapsed = std::chrono::duration<double, std::milli>(
                                                          std::chrono::steady_clock::now() - selectionStartedAt)
                                                          .count();
                        context_.onProgress(context_.runToken, pipeline::kStageSelect,
                                            core::constants::kPipelineProgressAnalyzeWeight +
                                                core::constants::kPipelineProgressSelectWeight,
                                            progress_messages::text(progress_messages::MessageKey::SelectionCompleted),
                                            selectionElapsed);
                    }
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
