// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_REEXTRACT_OPERATION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_REEXTRACT_OPERATION_H

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <memory>
#include <vector>

#include "core/error.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_ports/workflow_detect_port.h"

namespace david303ttl::wfcTTL::ui::operations {

struct ReextractOperationResult
{
    bool success{false};
    bool cancelled{false};
    std::optional<core::ErrorCode> error;
    std::string errorDetail;
    std::optional<AnalysisData> updatedCache;
};

class ReextractOperation : public OperationBase, public std::enable_shared_from_this<ReextractOperation>
{
  public:
    using CompletionCallback = std::function<void(ReextractOperationResult)>;

    struct Context
    {
        uint64_t runToken{0};
        std::optional<AnalysisData> cache;
        std::vector<DetectedCycleCandidate> candidates;
        RuntimeSettingsSnapshot settingsSnapshot;
        std::function<bool()> externalCancelRequested;
        CompletionCallback onComplete;
    };

    explicit ReextractOperation(Context context);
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
