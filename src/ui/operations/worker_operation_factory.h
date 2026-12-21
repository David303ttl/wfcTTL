// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_WORKER_OPERATION_FACTORY_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_WORKER_OPERATION_FACTORY_H

#include <functional>
#include <memory>
#include <unordered_map>

#include "operation_base.h"

namespace david303ttl::wfcTTL::ui {

enum class WorkerOperation;

}

namespace david303ttl::wfcTTL::ui::operations {

class WorkerOperationFactory
{
  public:
    using OperationCreator = std::function<std::shared_ptr<IOperation>()>;

    WorkerOperationFactory() = default;
    ~WorkerOperationFactory() = default;

    WorkerOperationFactory(const WorkerOperationFactory&) = delete;
    WorkerOperationFactory& operator=(const WorkerOperationFactory&) = delete;
    WorkerOperationFactory(WorkerOperationFactory&&) = delete;
    WorkerOperationFactory& operator=(WorkerOperationFactory&&) = delete;

    void registerOperation(WorkerOperation type, OperationCreator creator);
    [[nodiscard]] std::shared_ptr<IOperation> create(WorkerOperation type) const;

  private:
    std::unordered_map<WorkerOperation, OperationCreator> creators_;
};

}

#endif
