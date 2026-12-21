// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/operation_base.h"

namespace david303ttl::wfcTTL::ui::operations {

void OperationBase::requestCancel()
{
    cancelRequested_.store(true, std::memory_order_relaxed);
}

bool OperationBase::beginRun()
{
    return !started_.exchange(true, std::memory_order_relaxed);
}

bool OperationBase::isCancellationRequested() const
{
    return cancelRequested_.load(std::memory_order_relaxed);
}

}
