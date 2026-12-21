// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/operations/operation_registry.h"

#include "ui/operations/analyze_operation.h"
#include "ui/operations/export_operation.h"
#include "ui/operations/save_cycles_operation.h"
#include "ui/operations/reextract_operation.h"
#include "ui/operations/selection_operation.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui::operations {
namespace {

template <typename Operation>
std::shared_ptr<IOperation> createOperation()
{
    return std::make_shared<Operation>(typename Operation::Context{});
}

}

void initializeOperationRegistry(WorkerOperationFactory &factory)
{
    factory.registerOperation(WorkerOperation::Analyze, createOperation<AnalyzeOperation>);
    factory.registerOperation(WorkerOperation::Reextract, createOperation<ReextractOperation>);
    factory.registerOperation(WorkerOperation::AutoPick, createOperation<SelectionOperation>);
    factory.registerOperation(WorkerOperation::Repick, createOperation<SelectionOperation>);
    factory.registerOperation(WorkerOperation::GenerateChainSet, createOperation<SelectionOperation>);
    factory.registerOperation(WorkerOperation::Export, createOperation<ExportOperation>);
    factory.registerOperation(WorkerOperation::SaveCycles, createOperation<SaveCyclesOperation>);
}

}
