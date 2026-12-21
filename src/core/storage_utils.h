// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_STORAGE_UTILS_H
#define DAVID303TTL_WFCTTL_CORE_STORAGE_UTILS_H

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "core/constants.h"
#include "core/error.h"
#include "core/result.h"

namespace david303ttl::wfcTTL::core::storage {

class ExclusiveFileLock
{
  public:
    ExclusiveFileLock() = default;
    ExclusiveFileLock(const ExclusiveFileLock &) = delete;
    ExclusiveFileLock &operator=(const ExclusiveFileLock &) = delete;
    ExclusiveFileLock(ExclusiveFileLock &&other) noexcept = default;
    ExclusiveFileLock &operator=(ExclusiveFileLock &&other) noexcept = default;
    ~ExclusiveFileLock() = default;

    [[nodiscard]] static Result<ExclusiveFileLock> acquire(const std::filesystem::path &path,
                                                           ErrorCode errorCode);

  private:
    struct HandleCloser
    {
        void operator()(void *handle) const noexcept;
    };

    explicit ExclusiveFileLock(std::unique_ptr<void, HandleCloser> handle) noexcept
        : handle_(std::move(handle))
    {
    }

    std::unique_ptr<void, HandleCloser> handle_;
};

[[nodiscard]] bool isSafeGeneratedId(const std::string &value);
[[nodiscard]] bool isValidFileName(std::string_view name);
[[nodiscard]] Result<std::filesystem::path> joinName(const std::filesystem::path &root, std::string_view name,
                                                     ErrorCode errorCode);
[[nodiscard]] std::string appendCollisionSuffix(const std::string &base, int suffix,
                                                int width = core::constants::kCollisionSuffixWidth);
[[nodiscard]] Result<std::string> resolveCollisionId(const std::filesystem::path &parent, const std::string &base);
[[nodiscard]] std::string pathToUtf8(const std::filesystem::path &path);
[[nodiscard]] std::string pathToPortableUtf8(const std::filesystem::path &path);
[[nodiscard]] std::filesystem::path pathFromUtf8(std::string_view utf8);

[[nodiscard]] Result<void> ensureDirectory(const std::filesystem::path &path,
                                           ErrorCode errorCode = ErrorCode::ExportWriteFailed);
[[nodiscard]] Result<void> removeIfExists(const std::filesystem::path &path,
                                          ErrorCode errorCode = ErrorCode::ExportWriteFailed);
[[nodiscard]] Result<void> writeUtf8NoBom(const std::filesystem::path &path, std::string_view content,
                                          ErrorCode errorCode);
[[nodiscard]] Result<std::string> readUtf8Text(const std::filesystem::path &path, ErrorCode errorCode);
[[nodiscard]] std::error_code renameWithRetry(const std::filesystem::path &from, const std::filesystem::path &to);
[[nodiscard]] Result<void> writeUtf8Atomically(const std::filesystem::path &path, std::string_view content,
                                               ErrorCode errorCode);

}

#endif
