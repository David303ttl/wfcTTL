// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_EXPORT_OPERATION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_EXPORT_OPERATION_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <memory>
#include <string_view>
#include <vector>

#include "core/error.h"
#include "core/result.h"
#include "pipeline/library_index.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::ui::operations {

struct ExportOperationResult
{
    bool success{false};
    bool cancelled{false};
    bool partialSuccess{false};
    std::optional<core::ErrorCode> error;
    std::string errorDetail;
    std::string partialSummary;
    std::filesystem::path exportedDir;
};

class ExportOperation : public OperationBase, public std::enable_shared_from_this<ExportOperation>
{
  public:
    using CompletionCallback = std::function<void(ExportOperationResult)>;

    struct Context
    {
        uint64_t runToken{0};
        CycleSourceSnapshot cycleSource;
        std::vector<LibraryCycleSource> libraryCycles;
        int targetCount{0};
        int frameLength{0};
        int chainMultiplier{0};
        std::vector<std::string> chainLabels;
        std::filesystem::path exportFolder;
        std::string exportId;
        std::optional<WorkingRegionSnapshot> workingRegion;
        RuntimeSettingsSnapshot settingsSnapshot;
        std::function<bool()> externalCancelRequested;
        WorkerProgressCallback onProgress;
        CompletionCallback onComplete;
    };

    explicit ExportOperation(Context context);
    void setContext(Context context);
    [[nodiscard]] bool canExecute(
        const RuntimeSettingsSnapshot& settings,
        const WorkflowModel* workflow) const override;
    void start() override;
    void requestCancel() override;

  private:
    [[nodiscard]] bool shouldCancel() const;
    void runWorker();

    Context context_;
    pipeline::CancellationToken cancelToken_;
};

}

#endif
