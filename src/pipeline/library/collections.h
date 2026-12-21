// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#pragma once

#include <functional>
#include <span>
#include <unordered_set>

#include "pipeline/library/library_writer.h"
#include "pipeline/library_index.h"

namespace david303ttl::wfcTTL::pipeline::library {

struct CollectionMatches
{
    std::unordered_set<std::string> unique;
    std::unordered_set<std::string> rejected;
    size_t unreadable{};
};

[[nodiscard]] CollectionMatches classifyCollections(std::span<const LibraryIndexEntry> entries, float limit,
                                                     const std::function<bool()> &cancelled);

[[nodiscard]] core::Result<SaveCyclesResult> saveCollection(const std::filesystem::path &root,
                                                            const std::string &groupId, const std::string &name,
                                                            std::span<const LibraryIndexEntry> entries,
                                                            const CancellationToken &cancel);

[[nodiscard]] core::Result<CycleTable> renameCollection(const std::filesystem::path &root,
                                                        const std::string &groupId,
                                                        std::string name);
}
