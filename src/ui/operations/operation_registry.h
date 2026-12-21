// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_REGISTRY_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_REGISTRY_H

#include "worker_operation_factory.h"

namespace david303ttl::wfcTTL::ui::operations {

void initializeOperationRegistry(WorkerOperationFactory& factory);

}

#endif
