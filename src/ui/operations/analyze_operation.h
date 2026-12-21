// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_ANALYZE_OPERATION_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_ANALYZE_OPERATION_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <memory>
#include <string_view>

#include "core/error.h"
#include "io/audio_file_loader.h"
#include "pipeline/command_context.h"
#include "ui/operations/operation_base.h"
#include "ui/operations/operation_data.h"
#include "ui/runtime_settings.h"

namespace david303ttl::wfcTTL::ui::operations {

struct AnalyzeOperationResult
{
    bool success{false};
    bool cancelled{false};
    std::optional<core::ErrorCode> error;
    std::string errorDetail;
    std::shared_ptr<const AnalysisData> cache;
    std::vector<size_t> visibleIndices;
};

class AnalyzeOperation : public OperationBase, public std::enable_shared_from_this<AnalyzeOperation>
{
  public:
    using CompletionCallback = std::function<void(AnalyzeOperationResult)>;

    struct Context
    {
        uint64_t runToken{0};
        std::filesystem::path sourcePath;
        std::optional<pipeline::AnalysisWindow> analysisWindow;
        int processingSampleRate{core::constants::kDefaultSampleRate};
        RuntimeSettingsSnapshot settingsSnapshot;
        std::shared_ptr<const AnalysisData> cachedDetection;
        std::function<bool()> externalCancelRequested;
        WorkerProgressCallback onProgress;
        CompletionCallback onComplete;
    };

    explicit AnalyzeOperation(Context context);
    void start() override;

    void setContext(Context context);

    [[nodiscard]] bool canExecute(
        const RuntimeSettingsSnapshot& settings,
        const WorkflowModel* workflow) const override;

  private:
    [[nodiscard]] bool shouldCancel() const;
    void runWorker();
    void filterResults(AnalyzeOperationResult &result) const;

    Context context_;
};

namespace detail {

[[nodiscard]] core::Result<io::DecodeWindow>
buildAnalyzeDecodeWindow(const std::filesystem::path& sourcePath, const std::optional<pipeline::AnalysisWindow>& window,
                         int processingSampleRate);

}

}

#endif
