// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKER_COORDINATOR_H
#define DAVID303TTL_WFCTTL_UI_WORKER_COORDINATOR_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/operations/worker_operation_factory.h"

namespace david303ttl::wfcTTL::ui {

class WorkerCoordinator
{
  public:
    using AnalysisCache = operations::AnalysisData;
    using AnalysisCachePtr = std::shared_ptr<const AnalysisCache>;
    WorkerCoordinator();
    ~WorkerCoordinator();

    WorkerCoordinator(const WorkerCoordinator &) = delete;
    WorkerCoordinator &operator=(const WorkerCoordinator &) = delete;
    WorkerCoordinator(WorkerCoordinator &&) = delete;
    WorkerCoordinator &operator=(WorkerCoordinator &&) = delete;

    [[nodiscard]] uint64_t beginWorkerRun();

    [[nodiscard]] bool isWorkerRunActive(uint64_t runToken) const;

    [[nodiscard]] double workerRunElapsedMs(uint64_t runToken) const;

    [[nodiscard]] bool isWorkerCancelRequested(uint64_t runToken) const;
    [[nodiscard]] std::function<bool()> workerCancellationCheck() const;

    void requestWorkerCancel();

    void clearActiveOperation();

    void setActiveOperation(std::shared_ptr<operations::IOperation> operation);

    [[nodiscard]] bool publishWorkerProgress(uint64_t runToken, std::string stage, float normalizedProgress,
                                             std::string_view message, double elapsedMs);

    void clearWorkerProgress();

    [[nodiscard]] std::string workerProgressLine() const;

    [[nodiscard]] AnalysisCachePtr currentAnalysisCache() const;

    void setAnalysisCache(AnalysisCachePtr cache, std::vector<size_t> visibleIndices);
    [[nodiscard]] const std::vector<size_t> &visibleCycleIndices() const { return visibleIndices_; }

    void clearAnalysisCache();

    [[nodiscard]] operations::WorkerOperationFactory& operationFactory() noexcept;

  private:
    mutable std::mutex workerStateMutex_;
    uint64_t workerRunToken_{0};
    std::chrono::steady_clock::time_point workerRunStartedAt_;
    std::shared_ptr<std::atomic_bool> workerCancelRequested_{std::make_shared<std::atomic_bool>(false)};

    bool workerProgressVisible_{false};
    std::string workerProgressStage_;
    std::string workerProgressMessage_;
    float workerProgressNormalized_{0.0f};
    double workerProgressElapsedMs_{0.0};

    mutable std::mutex analysisMutex_;
    AnalysisCachePtr analysisCache_;
    std::vector<size_t> visibleIndices_;

    mutable std::mutex activeOperationMutex_;
    std::shared_ptr<operations::IOperation> activeOperation_;

    operations::WorkerOperationFactory operationFactory_;
};

}

#endif
