// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_BATCH_OPERATION_REPORTING_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_BATCH_OPERATION_REPORTING_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace david303ttl::wfcTTL::pipeline::BatchOperationReporting
{

constexpr int kMaxErrorMessagesInSummary = 10;
constexpr size_t kTruncationMessageBufferSize = 256;
constexpr char kErrorTruncationMessage[] = "... and %d more error(s)";

enum class FileOperationStatus
{
    SUCCESS,
    FAILED,
    SKIPPED
};

struct FileOperationResult
{
    std::filesystem::path filePath;
    FileOperationStatus status;
    std::string errorMessage;
};

struct BatchOperationSummary
{
    int totalFiles{0};
    int successfulFiles{0};
    int failedFiles{0};
    int skippedFiles{0};
    std::vector<FileOperationResult> results;
};

[[nodiscard]] std::string generatePartialSuccessSummary(const BatchOperationSummary &summary);
[[nodiscard]] std::string categorizeErrorMessage(const std::string &errorCode,
                                                 const std::filesystem::path &filePath);

}

#endif
