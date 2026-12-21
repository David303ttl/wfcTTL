// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_COMPLETION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_COMPLETION_H

#include <cstdint>
#include <filesystem>

namespace david303ttl::wfcTTL {
namespace app {
class SessionManager;
}

namespace ui {
class WorkerCoordinator;
class WorkflowModel;
enum class WorkerOperation;

namespace operations {
struct AnalyzeOperationResult;
struct ReextractOperationResult;
struct SelectionOperationResult;
struct ExportOperationResult;
struct SaveCyclesOperationResult;

enum class CompletionEffect
{
    Ignored,
    Cancelled,
    Applied,
    AnalysisUpdated,
    AnalysisCleared
};

class OperationCompletion
{
  public:
    OperationCompletion(WorkflowModel &workflow, WorkerCoordinator &worker, app::SessionManager &session);

    [[nodiscard]] CompletionEffect apply(uint64_t runToken, const std::filesystem::path &sourcePath,
                                         AnalyzeOperationResult result);
    [[nodiscard]] CompletionEffect apply(uint64_t runToken, ReextractOperationResult result);
    [[nodiscard]] CompletionEffect apply(uint64_t runToken, WorkerOperation operation, SelectionOperationResult result);
    [[nodiscard]] CompletionEffect apply(uint64_t runToken, const ExportOperationResult &result);
    [[nodiscard]] CompletionEffect apply(uint64_t runToken, const SaveCyclesOperationResult &result);

  private:
    [[nodiscard]] CompletionEffect beginCompletion(uint64_t runToken, bool cancelled, bool committed = false);
    CompletionEffect finish(uint64_t runToken, WorkerOperation operation, CompletionEffect effect) const;

    WorkflowModel &workflow_;
    WorkerCoordinator &worker_;
    app::SessionManager &session_;
};
}
}
}

#endif
