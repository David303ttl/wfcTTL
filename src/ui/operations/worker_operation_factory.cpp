// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "worker_operation_factory.h"
#include <stdexcept>
#include <utility>

namespace david303ttl::wfcTTL::ui::operations {

void WorkerOperationFactory::registerOperation(const WorkerOperation type, OperationCreator creator)
{
    if (!creator)
    {
        throw std::invalid_argument("Operation creator cannot be null");
    }
    creators_[type] = std::move(creator);
}

std::shared_ptr<IOperation> WorkerOperationFactory::create(const WorkerOperation type) const
{
    const auto it = creators_.find(type);
    return it == creators_.end() ? nullptr : it->second();
}

}
