// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_SAVE_CYCLES_OPERATION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_SAVE_CYCLES_OPERATION_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "core/error.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library_index.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui::operations {

struct SaveCyclesOperationResult
{
    bool success{false};
    bool cancelled{false};
    std::optional<core::ErrorCode> error;
    std::string errorDetail;
    pipeline::library::CycleTable table;
    int savedCount{0};
    int unchangedCount{0};
};

class SaveCyclesOperation : public OperationBase, public std::enable_shared_from_this<SaveCyclesOperation>
{
  public:
    using CompletionCallback = std::function<void(SaveCyclesOperationResult)>;

    struct Context
    {
        uint64_t runToken{0};
        CycleSourceSnapshot cycleSource;
        std::filesystem::path libraryFolder;
        std::string groupId;
        std::string collectionName;
        std::vector<pipeline::LibraryIndexEntry> entries;
        std::filesystem::path sourceFile;
        int sampleRate{0};
        DetectionSettings detection;
        std::function<bool()> externalCancelRequested;
        WorkerProgressCallback onProgress;
        CompletionCallback onComplete;
    };

    explicit SaveCyclesOperation(Context context);
    void setContext(Context context);
    [[nodiscard]] bool canExecute(const RuntimeSettingsSnapshot &settings,
                                  const WorkflowModel *workflow) const override;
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
