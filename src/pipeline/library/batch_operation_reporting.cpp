// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/library/batch_operation_reporting.h"

#include <cstdio>
#include <sstream>

#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::pipeline::BatchOperationReporting
{

std::string generatePartialSuccessSummary(const BatchOperationSummary &summary)
{
    std::ostringstream stream;
    stream << "Operation completed with partial results:\n";
    stream << "  Total files: " << summary.totalFiles << "\n";
    stream << "  Successful: " << summary.successfulFiles << "\n";

    if (summary.failedFiles > 0)
    {
        stream << "  Failed: " << summary.failedFiles << "\n";
    }

    if (summary.skippedFiles > 0)
    {
        stream << "  Skipped: " << summary.skippedFiles << "\n";
    }

    if (summary.failedFiles > 0)
    {
        stream << "\nErrors:\n";
        int errorCount = 0;
        for (const auto &result : summary.results)
        {
            if (result.status == FileOperationStatus::FAILED && errorCount < kMaxErrorMessagesInSummary)
            {
                const auto categorizedMsg = categorizeErrorMessage(result.errorMessage, result.filePath);
                stream << "  - " << core::storage::pathToUtf8(result.filePath) << ": " << categorizedMsg << "\n";
                ++errorCount;
            }
        }

        if (summary.failedFiles > kMaxErrorMessagesInSummary)
        {
            const int remainingErrors = summary.failedFiles - kMaxErrorMessagesInSummary;
            char truncationMsg[kTruncationMessageBufferSize];
            std::snprintf(truncationMsg, sizeof(truncationMsg), kErrorTruncationMessage, remainingErrors);
            stream << "  " << truncationMsg << "\n";
        }
    }

    return stream.str();
}

std::string categorizeErrorMessage(const std::string &errorCode, const std::filesystem::path &filePath)
{
    const auto namePath = filePath.filename().empty() ? filePath : filePath.filename();
    const std::string filename = core::storage::pathToUtf8(namePath);

    if (errorCode.find("DISK_FULL") != std::string::npos)
    {
        return "Disk full. Free up space or choose a different location.";
    }
    if (errorCode.find("PERMISSION_DENIED") != std::string::npos)
    {
        return "Permission denied. Check folder permissions for " + filename;
    }
    if (errorCode.find("INVALID_PATH") != std::string::npos)
    {
        return "Invalid path. Check the destination location.";
    }
    if (errorCode.find("NETWORK_DISCONNECT") != std::string::npos)
    {
        return "Network drive disconnected. Reconnect and try again.";
    }
    if (errorCode.find("IO_ERROR") != std::string::npos)
    {
        return "I/O error. Check file system and try again.";
    }
    if (errorCode.find("FILE_NOT_FOUND") != std::string::npos)
    {
        return "Source file not found: " + filename;
    }
    if (errorCode.find("WRITE_FAILED") != std::string::npos)
    {
        return "Failed to write " + filename + ". Check disk space and permissions.";
    }
    if (errorCode.find("PREPARATION_FAILED") != std::string::npos)
    {
        return "Failed to prepare " + filename + ". Check source file integrity.";
    }
    if (errorCode.find("COMMIT_FAILED") != std::string::npos)
    {
        return "Failed to commit " + filename + ". Check destination permissions.";
    }
    return "Operation failed for " + filename + ": " + errorCode;
}

}
