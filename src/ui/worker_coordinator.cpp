// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/worker_coordinator.h"
#include "ui/operations/operation_registry.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <sstream>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr int kProgressPercentScale = 100;
constexpr double kElapsedMsMin = 0.0;
constexpr char kProgressCancelRequested[] = "Cancel requested; waiting for stage boundary";
}

WorkerCoordinator::WorkerCoordinator()
{
    initializeOperationRegistry(operationFactory_);
}

WorkerCoordinator::~WorkerCoordinator()
{
    workerCancelRequested_->store(true);
}

uint64_t WorkerCoordinator::beginWorkerRun()
{
    const std::scoped_lock lock(workerStateMutex_);
    ++workerRunToken_;
    workerRunStartedAt_ = std::chrono::steady_clock::now();
    workerCancelRequested_->store(true);
    workerCancelRequested_ = std::make_shared<std::atomic_bool>(false);
    workerProgressVisible_ = false;
    workerProgressStage_.clear();
    workerProgressMessage_.clear();
    workerProgressNormalized_ = core::constants::kProgressMin;
    workerProgressElapsedMs_ = kElapsedMsMin;
    return workerRunToken_;
}

bool WorkerCoordinator::isWorkerRunActive(const uint64_t runToken) const
{
    const std::scoped_lock lock(workerStateMutex_);
    return workerRunToken_ == runToken;
}

double WorkerCoordinator::workerRunElapsedMs(const uint64_t runToken) const
{
    const std::scoped_lock lock(workerStateMutex_);
    if (workerRunToken_ != runToken)
    {
        return kElapsedMsMin;
    }
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - workerRunStartedAt_).count();
}

bool WorkerCoordinator::isWorkerCancelRequested(const uint64_t runToken) const
{
    const std::scoped_lock lock(workerStateMutex_);
    return workerRunToken_ == runToken && workerCancelRequested_->load();
}

std::function<bool()> WorkerCoordinator::workerCancellationCheck() const
{
    const std::scoped_lock lock(workerStateMutex_);
    return [cancelled = workerCancelRequested_]() { return cancelled->load(); };
}

void WorkerCoordinator::requestWorkerCancel()
{
    std::shared_ptr<operations::IOperation> operationToCancel;
    {
        const std::scoped_lock lock(workerStateMutex_);
        workerCancelRequested_->store(true);
        workerProgressVisible_ = true;
        workerProgressMessage_ = kProgressCancelRequested;
    }
    {
        const std::scoped_lock operationLock(activeOperationMutex_);
        operationToCancel = activeOperation_;
    }
    if (operationToCancel != nullptr)
    {
        operationToCancel->requestCancel();
    }
}

void WorkerCoordinator::clearActiveOperation()
{
    const std::scoped_lock lock(activeOperationMutex_);
    activeOperation_.reset();
}

void WorkerCoordinator::setActiveOperation(std::shared_ptr<operations::IOperation> operation)
{
    const std::scoped_lock lock(activeOperationMutex_);
    activeOperation_ = std::move(operation);
}

bool WorkerCoordinator::publishWorkerProgress(const uint64_t runToken, std::string stage,
                                               const float normalizedProgress, const std::string_view message,
                                               const double elapsedMs)
{
    const std::scoped_lock lock(workerStateMutex_);
    if (workerRunToken_ != runToken)
    {
        return false;
    }

    workerProgressVisible_ = true;
    workerProgressStage_ = std::move(stage);
    workerProgressMessage_ = message;
    workerProgressNormalized_ = std::clamp(normalizedProgress, core::constants::kProgressMin, core::constants::kProgressMax);
    workerProgressElapsedMs_ = std::max(kElapsedMsMin, elapsedMs);
    return true;
}

void WorkerCoordinator::clearWorkerProgress()
{
    const std::scoped_lock lock(workerStateMutex_);
    workerProgressVisible_ = false;
    workerProgressStage_.clear();
    workerProgressMessage_.clear();
    workerProgressNormalized_ = core::constants::kProgressMin;
    workerProgressElapsedMs_ = kElapsedMsMin;
}

std::string WorkerCoordinator::workerProgressLine() const
{
    std::scoped_lock lock(workerStateMutex_);
    if (!workerProgressVisible_)
    {
        return {};
    }

    std::ostringstream stream;
    stream << "Worker: " << workerProgressStage_ << " "
           << static_cast<int>(std::round(workerProgressNormalized_ * static_cast<float>(kProgressPercentScale))) << "%";
    if (!workerProgressMessage_.empty())
    {
        stream << " (" << workerProgressMessage_ << ')';
    }
    if (workerProgressElapsedMs_ > kElapsedMsMin)
    {
        stream << " " << static_cast<int>(std::round(workerProgressElapsedMs_)) << " ms";
    }
    return stream.str();
}

WorkerCoordinator::AnalysisCachePtr WorkerCoordinator::currentAnalysisCache() const
{
    const std::scoped_lock lock(analysisMutex_);
    return analysisCache_;
}

void WorkerCoordinator::setAnalysisCache(AnalysisCachePtr cache, std::vector<size_t> visibleIndices)
{
    const std::scoped_lock lock(analysisMutex_);
    analysisCache_ = std::move(cache);
    visibleIndices_ = std::move(visibleIndices);
}

void WorkerCoordinator::clearAnalysisCache()
{
    const std::scoped_lock lock(analysisMutex_);
    analysisCache_.reset();
    visibleIndices_.clear();
}

operations::WorkerOperationFactory& WorkerCoordinator::operationFactory() noexcept
{
    return operationFactory_;
}

}
