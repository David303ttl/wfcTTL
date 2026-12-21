// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_ORCHESTRATOR_H
#define DAVID303TTL_WFCTTL_PIPELINE_ORCHESTRATOR_H

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/audio_buffer.h"
#include "core/id_generator.h"
#include "core/result.h"
#include "pipeline/command.h"
#include "pipeline/command_context.h"
#include "pipeline/library_index.h"

namespace david303ttl::wfcTTL::pipeline {

enum class TerminalState
{
    Completed,
    Cancelled,
    Failed
};

struct PipelineProgress
{
    std::string runId;
    std::string sessionId;
    std::string exportId;
    std::string stageName;
    float normalizedProgress{0.0f};
    std::string message;
    std::optional<core::ErrorCode> errorCode;
    double stageElapsedMs{0.0};
};

struct PipelineConfig
{
    detection::Mode detectionMode{detection::Mode::Analysis};
    detection::Config detectionConfig;
    selection::Config selectionConfig;
    exporting::PackagingConfig packagingConfig;
    std::filesystem::path sourceFile;
    std::string sessionId;
    uint64_t runSeed{0U};
    bool deterministicMode{true};
};

struct PipelineRequest
{
    core::AudioBuffer input;
    PipelineConfig config;
};

struct PipelineReport
{
    struct StageTiming
    {
        std::string stageName;
        double elapsedMs{0.0};
    };

    std::string runId;
    std::string sessionId;
    std::string exportId;
    TerminalState terminalState{TerminalState::Failed};
    detection::DetectionResult detectionResult;
    selection::Result selectionResult;
    exporting::PackageResult packageResult;
    std::vector<std::string> stageSequence;
    std::vector<StageTiming> stageTimings;
    std::vector<std::string> warnings;
    std::thread::id workerThreadId;
    std::chrono::milliseconds duration{0};
    bool determinismVerified{false};
    std::optional<std::string> failureStage;
    std::optional<core::ErrorCode> failureCode;
};

class PipelineOrchestrator
{
  public:
    using ProgressCallback = std::function<void(const PipelineProgress &)>;

    core::Result<PipelineReport> run(const PipelineRequest &request, ProgressCallback progressCallback = {});
    void cancel() noexcept;

  private:
    [[nodiscard]] bool isCancelled() const noexcept;
    void emitProgress(const PipelineProgress &progress, const ProgressCallback &progressCallback);
    void buildCommandList();

    CancellationToken cancelToken_;
    std::mutex progressMutex_;
    std::vector<std::unique_ptr<Command>> commands_;
    core::IdGenerator idGenerator_;
};

}

#endif
