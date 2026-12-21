// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_SELECTION_OPERATION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_SELECTION_OPERATION_H

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <memory>
#include <string_view>
#include <vector>

#include "core/error.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui::operations {

struct SelectionOperationResult
{
    bool success{false};
    bool cancelled{false};
    std::optional<core::ErrorCode> error;
    std::string errorDetail;
    std::optional<std::vector<int>> selectedCycleIds;
    std::string summary;
};

class SelectionOperation : public OperationBase, public std::enable_shared_from_this<SelectionOperation>
{
  public:
    using CompletionCallback = std::function<void(SelectionOperationResult)>;

    struct Context
    {
        uint64_t runToken{0};
        WorkerOperation operation{WorkerOperation::AutoPick};
        CycleSourceSnapshot cycleSource;
        int targetCount{0};
        int chainMultiplier{0};
        int requestedTotal{0};
        RuntimeSettingsSnapshot settingsSnapshot;
        std::function<bool()> externalCancelRequested;
        WorkerProgressCallback onProgress;
        CompletionCallback onComplete;
    };

    explicit SelectionOperation(Context context);
    void setContext(Context context);
    [[nodiscard]] bool canExecute(
        const RuntimeSettingsSnapshot& settings,
        const WorkflowModel* workflow) const override;
    void start() override;

  private:
    [[nodiscard]] bool shouldCancel() const;
    void runWorker();

    Context context_;
};

}

#endif
