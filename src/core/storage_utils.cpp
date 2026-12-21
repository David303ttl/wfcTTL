// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/storage_utils.h"
#include "core/input_limits.h"
#include "core/string_utils.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <mutex>
#include <sstream>
#include <string_view>
#include <system_error>
#include <thread>

#include <windows.h>

namespace david303ttl::wfcTTL::core::storage {

namespace {

constexpr std::array<std::string_view, 22> kReservedWindowsNames{
    "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
    "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
    "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
constexpr int kRenameAttempts = 20;
constexpr auto kRenameRetryDelay = std::chrono::milliseconds(25);
constexpr int kCollisionSuffixFirst = core::constants::kDefaultCycleIdOffset;
constexpr int kCollisionSuffixMax = 99;
constexpr DWORD kUtf8ValidationFlags = MB_ERR_INVALID_CHARS;
constexpr size_t kMaxFileNameUtf16Units = 255;
constexpr int kAtomicWriteTemporaryNameAttempts = 16;
constexpr wchar_t kAtomicWriteLockName[] = L".wfc_atomic_write.lock";

std::mutex atomicWriteMutex;

[[nodiscard]] HANDLE createAtomicTemporaryFile(const std::filesystem::path &path,
                                              std::filesystem::path &temporaryPath)
{
    alignas(8) static volatile LONG64 nextTemporaryId = 0;
    for (int attempt = 0; attempt < kAtomicWriteTemporaryNameAttempts; ++attempt)
    {
        const auto temporaryId = ::InterlockedIncrement64(&nextTemporaryId);
        temporaryPath = path.parent_path() /
                        (L".wfc_atomic_" + std::to_wstring(::GetCurrentProcessId()) + L"_" +
                         std::to_wstring(temporaryId) + L".tmp");
        const auto handle = ::CreateFileW(temporaryPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                          FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (handle != INVALID_HANDLE_VALUE || ::GetLastError() != ERROR_FILE_EXISTS)
        {
            return handle;
        }
    }
    ::SetLastError(ERROR_FILE_EXISTS);
    return INVALID_HANDLE_VALUE;
}

[[nodiscard]] bool writeAll(HANDLE handle, const std::string_view content)
{
    size_t writtenTotal = 0;
    while (writtenTotal < content.size())
    {
        const auto remaining = content.size() - writtenTotal;
        const auto chunkSize = static_cast<DWORD>(std::min<size_t>(remaining, MAXDWORD));
        DWORD written = 0;
        if (::WriteFile(handle, content.data() + writtenTotal, chunkSize, &written, nullptr) == 0 || written == 0)
        {
            return false;
        }
        writtenTotal += written;
    }
    return true;
}

}

void ExclusiveFileLock::HandleCloser::operator()(void *handle) const noexcept
{
    static_cast<void>(::CloseHandle(handle));
}

Result<ExclusiveFileLock> ExclusiveFileLock::acquire(const std::filesystem::path &path,
                                                      const ErrorCode errorCode)
{
    if (path.empty())
    {
        return makeError(errorCode);
    }
    if (!path.parent_path().empty())
    {
        const auto ensureParent = ensureDirectory(path.parent_path(), errorCode);
        if (!ensureParent)
        {
            return ensureParent.error();
        }
    }

    constexpr DWORD kLockAccess = DELETE | GENERIC_READ | GENERIC_WRITE;
    constexpr DWORD kLockShareMode = 0;
    constexpr DWORD kLockOpenDisposition = OPEN_ALWAYS;
    constexpr DWORD kLockFlags = FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE;
    const auto handle = ::CreateFileW(path.c_str(), kLockAccess, kLockShareMode, nullptr, kLockOpenDisposition,
                                      kLockFlags, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return makeError(errorCode);
    }
    return ExclusiveFileLock(std::unique_ptr<void, HandleCloser>(handle));
}

bool isSafeGeneratedId(const std::string &value)
{
    if (value.empty() || value.back() == ' ' || value.back() == '.')
    {
        return false;
    }

    if (!std::all_of(value.begin(), value.end(), [](const char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        }))
    {
        return false;
    }

    const auto lowered = core::toLowerAscii(value);
    return std::find(kReservedWindowsNames.begin(), kReservedWindowsNames.end(), lowered) ==
           kReservedWindowsNames.end();
}

bool isValidFileName(const std::string_view name)
{
    if (name.empty() || name.back() == ' ' || name.back() == '.')
    {
        return false;
    }
    constexpr std::string_view kForbidden = "<>:\"/\\|?*";
    if (std::any_of(name.begin(), name.end(), [kForbidden](const char c) {
            return static_cast<unsigned char>(c) < 32U || kForbidden.find(c) != std::string_view::npos;
        }))
    {
        return false;
    }
    const auto native = pathFromUtf8(name).native();
    if (native.empty() || native.size() > kMaxFileNameUtf16Units)
    {
        return false;
    }
    const auto base = core::toLowerAscii(std::string(name.substr(0, name.find('.'))));
    return std::find(kReservedWindowsNames.begin(), kReservedWindowsNames.end(), base) == kReservedWindowsNames.end();
}

Result<std::filesystem::path> joinName(const std::filesystem::path &root, const std::string_view name,
                                       const ErrorCode errorCode)
{
    if (root.empty() || !isValidFileName(name))
    {
        return Error{errorCode, "Name is not a single valid Windows file or folder name."};
    }
    return root / pathFromUtf8(name);
}

std::string appendCollisionSuffix(const std::string &base, const int suffix, const int width)
{
    std::ostringstream stream;
    stream << base << "_c" << std::setw(width) << std::setfill('0') << suffix;
    return stream.str();
}

Result<std::string> resolveCollisionId(const std::filesystem::path &parent, const std::string &base)
{
    std::error_code error;
    if (!std::filesystem::exists(parent / pathFromUtf8(base), error) && !error)
    {
        return base;
    }
    if (error)
    {
        return makeError(ErrorCode::StorageCommitFailed);
    }

    for (int suffix = kCollisionSuffixFirst; suffix <= kCollisionSuffixMax; ++suffix)
    {
        const auto candidate = appendCollisionSuffix(base, suffix);
        error.clear();
        if (!std::filesystem::exists(parent / pathFromUtf8(candidate), error) && !error)
        {
            return candidate;
        }
        if (error)
        {
            return makeError(ErrorCode::StorageCommitFailed);
        }
    }

    return Error{ErrorCode::StorageCommitFailed, "The export ID and all supported collision IDs are already in use."};
}

std::string pathToUtf8(const std::filesystem::path &path)
{
    return path.u8string();
}

std::string pathToPortableUtf8(const std::filesystem::path &path)
{
    auto normalized = path.lexically_normal();
    auto utf8 = pathToUtf8(normalized);
    std::replace(utf8.begin(), utf8.end(), '\\', '/');
    return utf8;
}

std::filesystem::path pathFromUtf8(const std::string_view utf8)
{
    if (utf8.empty() || utf8.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
    {
        return {};
    }

    const auto inputLength = static_cast<int>(utf8.size());
    const auto wideLength =
        ::MultiByteToWideChar(CP_UTF8, kUtf8ValidationFlags, utf8.data(), inputLength, nullptr, 0);
    if (wideLength <= 0)
    {
        return {};
    }

    std::wstring wide(static_cast<size_t>(wideLength), L'\0');
    const auto written =
        ::MultiByteToWideChar(CP_UTF8, kUtf8ValidationFlags, utf8.data(), inputLength, wide.data(), wideLength);
    if (written <= 0)
    {
        return {};
    }

    return std::filesystem::path(std::move(wide));
}

Result<void> ensureDirectory(const std::filesystem::path &path, const ErrorCode errorCode)
{
    std::error_code error;
    static_cast<void>(std::filesystem::create_directories(path, error));
    if (error)
    {
        return makeError(errorCode);
    }
    return {};
}

Result<void> removeIfExists(const std::filesystem::path &path, const ErrorCode errorCode)
{
    std::error_code error;
    if (std::filesystem::exists(path, error))
    {
        error.clear();
        static_cast<void>(std::filesystem::remove_all(path, error));
        if (error)
        {
            return makeError(errorCode);
        }
    }
    else if (error)
    {
        return makeError(errorCode);
    }
    return {};
}

Result<void> writeUtf8NoBom(const std::filesystem::path &path, const std::string_view content,
                            const ErrorCode errorCode)
{
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open())
    {
        return makeError(errorCode);
    }

    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    stream.flush();
    if (!stream.good())
    {
        return makeError(errorCode);
    }

    stream.close();
    if (!stream)
    {
        return makeError(errorCode);
    }

    return {};
}

Result<std::string> readUtf8Text(const std::filesystem::path &path, const ErrorCode errorCode)
{
    std::error_code sizeError;
    const auto size = std::filesystem::file_size(path, sizeError);
    if (sizeError)
    {
        return makeError(errorCode);
    }
    if (size > InputLimits::toBytes(inputLimits().metadataMiB))
    {
        return Error{errorCode, "Metadata file is larger than the metadata size limit set on the Settings tab."};
    }
    std::ifstream stream(path, std::ios::binary);
    if (!stream.is_open())
    {
        return makeError(errorCode);
    }

    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

std::error_code renameWithRetry(const std::filesystem::path &from, const std::filesystem::path &to)
{
    std::error_code error;
    for (int attempt = 0; attempt < kRenameAttempts; ++attempt)
    {
        if (attempt > 0)
        {
            std::this_thread::sleep_for(kRenameRetryDelay);
        }
        std::filesystem::rename(from, to, error);
        const bool transient = error.category() == std::system_category() &&
                               (error.value() == ERROR_ACCESS_DENIED || error.value() == ERROR_SHARING_VIOLATION);
        if (!transient)
        {
            break;
        }
    }
    return error;
}

Result<void> writeUtf8Atomically(const std::filesystem::path &path, const std::string_view content,
                                const ErrorCode errorCode)
{
    const std::scoped_lock processWriteLock(atomicWriteMutex);
    const auto writeLock = ExclusiveFileLock::acquire(path.parent_path() / kAtomicWriteLockName, errorCode);
    if (!writeLock)
    {
        return writeLock.error();
    }

    std::filesystem::path temporary;
    const auto handle = createAtomicTemporaryFile(path, temporary);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return makeError(errorCode);
    }

    const auto writeSucceeded = writeAll(handle, content) && ::FlushFileBuffers(handle) != 0;
    const auto closeSucceeded = ::CloseHandle(handle) != 0;
    if (!writeSucceeded || !closeSucceeded)
    {
        static_cast<void>(::DeleteFileW(temporary.c_str()));
        return makeError(errorCode);
    }

    if (::MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0)
    {
        static_cast<void>(::DeleteFileW(temporary.c_str()));
        return makeError(errorCode);
    }
    return {};
}

}
