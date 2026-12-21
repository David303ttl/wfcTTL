// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/operation_completion.h"

#include <numeric>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "app/session_manager.h"
#include "core/diagnostic_log.h"
#include "ui/helpers/label_formatter.h"
#include "ui/operations/analyze_operation.h"
#include "ui/operations/export_operation.h"
#include "ui/operations/save_cycles_operation.h"
#include "ui/operations/reextract_operation.h"
#include "ui/operations/selection_operation.h"
#include "ui/worker_coordinator.h"
#include "ui/workflow_model.h"

namespace david303ttl::wfcTTL::ui::operations {
namespace {

std::optional<DetectionCandidateSet> cycleCandidates(const AnalysisData &cache, const std::vector<size_t> &visibleIndices)
{
    DetectionCandidateSet candidateSet;
    candidateSet.sourceLengthSamples = static_cast<int>(cache.overview->samples()->size());
    if (cache.stableCycleIds.size() != cache.detection.cycles.size())
    {
        return std::nullopt;
    }
    candidateSet.candidates.reserve(visibleIndices.size());
    std::unordered_set<std::string> uniqueIds;
    for (const auto index : visibleIndices)
    {
        if (index >= cache.detection.cycles.size())
        {
            return std::nullopt;
        }
        const auto &cycle = cache.detection.cycles[index];
        const auto &cycleId = cache.stableCycleIds[index];
        if (cycleId.empty() || cycle.startSample < 0 || cycle.endSample <= cycle.startSample ||
            cycle.endSample > candidateSet.sourceLengthSamples || !uniqueIds.insert(cycleId).second)
        {
            return std::nullopt;
        }
        candidateSet.candidates.push_back({cycleId, cycle.startSample, cycle.endSample});
    }
    if (candidateSet.sourceLengthSamples <= 0 || candidateSet.candidates.empty())
    {
        return std::nullopt;
    }
    return candidateSet;
}

}

OperationCompletion::OperationCompletion(WorkflowModel &workflow, WorkerCoordinator &worker,
                                         app::SessionManager &session)
    : workflow_(workflow), worker_(worker), session_(session)
{
}

CompletionEffect OperationCompletion::beginCompletion(const uint64_t runToken, const bool cancelled, const bool committed)
{
    const auto state = workflow_.runtimeState();
    if (!worker_.isWorkerRunActive(runToken) || (state != RuntimeState::Running && state != RuntimeState::Canceling))
    {
        return CompletionEffect::Ignored;
    }

    worker_.clearWorkerProgress();
    worker_.clearActiveOperation();
    if (!committed && (cancelled || state == RuntimeState::Canceling || worker_.isWorkerCancelRequested(runToken)))
    {
        workflow_.finishCancel();
        return CompletionEffect::Cancelled;
    }
    return CompletionEffect::Applied;
}

CompletionEffect OperationCompletion::finish(const uint64_t runToken, const WorkerOperation operation,
                                             const CompletionEffect effect) const
{
    if (effect == CompletionEffect::Ignored)
    {
        return effect;
    }

    const auto &error = workflow_.lastError();
    const auto cancelled = effect == CompletionEffect::Cancelled;
    const auto failed = !cancelled && error.has_value();
    std::string line = "name=" + helpers::LabelFormatter::workerOperationLabel(operation) +
                       " outcome=" + (cancelled ? "cancelled" : failed ? "failed" : "ok");
    if (failed)
    {
        line += " error=" + std::string(core::toString(error->code));
    }
    line += " elapsed_ms=" + std::to_string(static_cast<long long>(worker_.workerRunElapsedMs(runToken)));
    core::diagnostics::write(failed ? core::diagnostics::Level::Warning : core::diagnostics::Level::Info, "operation",
                             line);
    return effect;
}

CompletionEffect OperationCompletion::apply(const uint64_t runToken, const std::filesystem::path &sourcePath,
                                            AnalyzeOperationResult result)
{
    constexpr auto operation = WorkerOperation::Analyze;
    const auto effect = beginCompletion(runToken, result.cancelled);
    if (effect != CompletionEffect::Applied)
    {
        return finish(runToken, operation, effect);
    }

    if (result.success && result.cache && result.cache->sourcePath == sourcePath)
    {
        if (auto candidates = cycleCandidates(*result.cache, result.visibleIndices))
        {
            workflow_.completeOperation(operation, true, std::nullopt, std::nullopt, std::move(candidates));
            session_.reset();
            worker_.setAnalysisCache(std::move(result.cache), std::move(result.visibleIndices));
            workflow_.resetFrameViewViewports();
            return finish(runToken, operation, CompletionEffect::AnalysisUpdated);
        }
        result.error = core::ErrorCode::InvalidAudio;
        result.errorDetail = "Analyze returned invalid detected candidate spans.";
    }

    worker_.clearAnalysisCache();
    session_.reset();
    workflow_.completeOperation(operation, false, result.error, std::nullopt, std::nullopt,
                                std::move(result.errorDetail));
    return finish(runToken, operation, CompletionEffect::AnalysisCleared);
}

CompletionEffect OperationCompletion::apply(const uint64_t runToken, ReextractOperationResult result)
{
    constexpr auto operation = WorkerOperation::Reextract;
    const auto effect = beginCompletion(runToken, result.cancelled);
    if (effect != CompletionEffect::Applied)
    {
        return finish(runToken, operation, effect);
    }

    if (result.success && result.updatedCache)
    {
        std::vector<size_t> indices(result.updatedCache->detection.cycles.size());
        std::iota(indices.begin(), indices.end(), size_t{0});
        worker_.setAnalysisCache(std::make_shared<AnalysisData>(std::move(*result.updatedCache)), std::move(indices));
        workflow_.completeOperation(operation, true);
        return finish(runToken, operation, CompletionEffect::AnalysisUpdated);
    }

    const auto error = result.error.value_or(core::ErrorCode::InternalRuntimeError);
    workflow_.completeOperation(operation, false, error, std::nullopt, std::nullopt, result.errorDetail);
    return finish(runToken, operation, CompletionEffect::Applied);
}

CompletionEffect OperationCompletion::apply(const uint64_t runToken, const WorkerOperation operation,
                                            SelectionOperationResult result)
{
    const auto effect = beginCompletion(runToken, result.cancelled);
    if (effect == CompletionEffect::Applied)
    {
        workflow_.completeOperation(operation, result.success, result.error,
                                    std::move(result.selectedCycleIds), std::nullopt,
                                    std::move(result.errorDetail));
        if (result.success)
        {
            workflow_.setSelectionSummary(std::move(result.summary));
        }
    }
    return finish(runToken, operation, effect);
}

CompletionEffect OperationCompletion::apply(const uint64_t runToken, const ExportOperationResult &result)
{
    const auto effect = beginCompletion(runToken, result.cancelled, result.success);
    if (effect == CompletionEffect::Applied)
    {
        workflow_.completeOperation(WorkerOperation::Export, result.success, result.error, std::nullopt,
                                    std::nullopt, result.errorDetail);
    }
    return finish(runToken, WorkerOperation::Export, effect);
}

CompletionEffect OperationCompletion::apply(const uint64_t runToken, const SaveCyclesOperationResult &result)
{
    const auto effect = beginCompletion(runToken, result.cancelled, result.success);
    if (effect == CompletionEffect::Applied)
    {
        workflow_.completeOperation(WorkerOperation::SaveCycles, result.success, result.error, std::nullopt,
                                    std::nullopt, result.errorDetail);
    }
    return finish(runToken, WorkerOperation::SaveCycles, effect);
}
}
