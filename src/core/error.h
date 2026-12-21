// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_ERROR_H
#define DAVID303TTL_WFCTTL_CORE_ERROR_H

#include <string_view>

namespace david303ttl::wfcTTL::core {

enum class ErrorCode
{
    FileNotFound,
    UnsupportedFormat,
    InvalidAudio,
    AudioTooShort,
    InputTooSilent,
    NotEnoughCyclesAfterDetection,
    UnderfilledSelectionExportBlocked,
    ExportWriteFailed,
    StorageCommitFailed,
    InternalRuntimeError,
    InvalidArgument,
    OperationCancelled
};

struct Error
{
    ErrorCode code;
    const char *message;

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return true; }
};

[[nodiscard]] constexpr std::string_view toString(ErrorCode code) noexcept
{
    switch (code)
    {
    case ErrorCode::FileNotFound:
        return "FILE_NOT_FOUND";
    case ErrorCode::UnsupportedFormat:
        return "UNSUPPORTED_FORMAT";
    case ErrorCode::InvalidAudio:
        return "INVALID_AUDIO";
    case ErrorCode::AudioTooShort:
        return "AUDIO_TOO_SHORT";
    case ErrorCode::InputTooSilent:
        return "INPUT_TOO_SILENT";
    case ErrorCode::NotEnoughCyclesAfterDetection:
        return "NOT_ENOUGH_CYCLES_AFTER_DETECTION";
    case ErrorCode::UnderfilledSelectionExportBlocked:
        return "UNDERFILLED_SELECTION_EXPORT_BLOCKED";
    case ErrorCode::ExportWriteFailed:
        return "EXPORT_WRITE_FAILED";
    case ErrorCode::StorageCommitFailed:
        return "STORAGE_COMMIT_FAILED";
    case ErrorCode::InternalRuntimeError:
        return "INTERNAL_RUNTIME_ERROR";
    case ErrorCode::InvalidArgument:
        return "INVALID_ARGUMENT";
    case ErrorCode::OperationCancelled:
        return "OPERATION_CANCELLED";
    }

    return "INTERNAL_RUNTIME_ERROR";
}

[[nodiscard]] constexpr const char *defaultMessage(ErrorCode code) noexcept
{
    switch (code)
    {
    case ErrorCode::AudioTooShort:
        return "Input is too short for stable SCW extraction (minimum: 250 ms).";
    case ErrorCode::InputTooSilent:
        return "Input level is too low after mono mix (minimum RMS: 1e-5).";
    case ErrorCode::NotEnoughCyclesAfterDetection:
        return "Detected fewer than 8 valid cycles. Use a more periodic source or adjust detection settings.";
    case ErrorCode::UnderfilledSelectionExportBlocked:
        return "Selection contains fewer cycles than requested frame count. Reduce frame count or re-run detection/selection.";
    case ErrorCode::ExportWriteFailed:
        return "Export failed while writing output files. Check the destination path and available disk space, then try again.";
    case ErrorCode::StorageCommitFailed:
        return "Failed to commit session data to library storage. Check folder permissions and available disk space, then try again.";
    case ErrorCode::InternalRuntimeError:
        return "The operation could not be completed due to an internal runtime error. Try again or adjust settings.";
    case ErrorCode::FileNotFound:
        return "The requested file could not be found.";
    case ErrorCode::UnsupportedFormat:
        return "The selected file format is not supported.";
    case ErrorCode::InvalidAudio:
        return "The input audio data is invalid or malformed.";
    case ErrorCode::InvalidArgument:
        return "One or more arguments provided to the function are invalid.";
    case ErrorCode::OperationCancelled:
        return "The operation was cancelled by the user.";
    }

    return "The operation could not be completed due to an internal runtime error. Try again or adjust settings.";
}

[[nodiscard]] constexpr Error makeError(ErrorCode code) noexcept
{
    return Error{code, defaultMessage(code)};
}

}

#endif
