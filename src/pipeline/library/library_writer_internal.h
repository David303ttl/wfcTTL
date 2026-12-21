// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_LIBRARY_WRITER_INTERNAL_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_LIBRARY_WRITER_INTERNAL_H

#include <filesystem>
#include <string>

#include "core/error.h"
#include "core/result.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::pipeline::library::detail {

inline constexpr char kGroupWriteLockPrefix[] = ".wfc_group_";
inline constexpr char kGroupWriteLockSuffix[] = ".lock";

[[nodiscard]] inline std::filesystem::path groupWriteLockPath(const std::filesystem::path &root,
                                                              const std::string &groupId)
{
    return root / core::storage::pathFromUtf8(std::string(kGroupWriteLockPrefix) + groupId +
                                              kGroupWriteLockSuffix);
}

[[nodiscard]] inline core::Result<core::storage::ExclusiveFileLock> lockGroupForWriting(
    const std::filesystem::path &root, const std::string &groupId)
{
    return core::storage::ExclusiveFileLock::acquire(groupWriteLockPath(root, groupId),
                                                      core::ErrorCode::StorageCommitFailed);
}

}

#endif
