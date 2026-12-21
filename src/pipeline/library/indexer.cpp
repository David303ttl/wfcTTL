// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/library/indexer.h"

#include <algorithm>
#include <system_error>

#include "core/error.h"
#include "core/storage_utils.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library_index.h"

namespace david303ttl::wfcTTL::pipeline {

namespace {

[[nodiscard]] bool entryOrder(const LibraryIndexEntry &lhs, const LibraryIndexEntry &rhs)
{
    if (lhs.groupId != rhs.groupId)
    {
        return lhs.groupId < rhs.groupId;
    }
    return lhs.cycleId < rhs.cycleId;
}

void appendGroupEntries(std::vector<LibraryIndexEntry> &entries, const std::filesystem::path &root,
                        const std::string &groupId, const library::CycleTable &table)
{
    const auto groupDir = root / core::storage::pathFromUtf8(groupId);
    for (const auto &row : table.rows)
    {
        LibraryIndexEntry entry;
        entry.stableCycleKey = library::cycleKey(groupId, row.id);
        entry.groupId = groupId;
        entry.collectionName = table.collectionName;
        entry.sourceFile = row.sourceFile;
        entry.sampleRate = row.sampleRate;
        entry.cycleId = row.id;
        entry.wavPath = groupDir / library::cycleWavFileName(row.id);
        entry.sourceStartSample = row.sourceStartSample;
        entry.sourceEndSample = row.sourceEndSample;
        entry.spectralCentroidHz = row.spectralCentroidHz;
        entry.f0Hz = row.f0Hz;
        entry.rms = row.rms;
        entry.displayName = row.name;
        entry.tags = row.tags;
        entries.push_back(std::move(entry));
    }
}

}

core::Result<LibraryIndex> LibraryIndexer::refresh(const std::filesystem::path &root) const
{
    LibraryIndex index;
    index.root = root;

    std::error_code ec;
    if (root.empty() || !std::filesystem::is_directory(root, ec))
    {
        return index;
    }

    std::vector<std::filesystem::path> groupDirs;
    for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code entryError;
        if (it->is_directory(entryError) && !entryError &&
            library::isValidGroupId(core::storage::pathToUtf8(it->path().filename())))
        {
            groupDirs.push_back(it->path());
        }
    }
    if (ec)
    {
        return core::Error{core::ErrorCode::StorageCommitFailed, "The library folder could not be listed."};
    }
    std::sort(groupDirs.begin(), groupDirs.end());

    for (const auto &groupDir : groupDirs)
    {
        std::error_code existsError;
        if (!std::filesystem::exists(groupDir / library::kCycleTableFileName, existsError))
        {
            continue;
        }
        const auto groupId = core::storage::pathToUtf8(groupDir.filename());
        const auto table = library::readCycleTable(groupDir);
        if (!table)
        {
            index.warnings.push_back("library_table_rejected:" + groupId + ": " + table.error().message);
            continue;
        }
        appendGroupEntries(index.entries, root, groupId, table.value());
    }

    std::sort(index.entries.begin(), index.entries.end(), entryOrder);
    return index;
}

library::CycleTable cycleTableForGroup(const LibraryIndex &index, const std::string &groupId)
{
    library::CycleTable table;
    for (const auto &entry : index.entries)
    {
        if (entry.groupId != groupId)
        {
            continue;
        }
        table.collectionName = entry.collectionName;
        library::CycleRow row;
        row.sourceFile = entry.sourceFile;
        row.sampleRate = entry.sampleRate;
        row.id = entry.cycleId;
        row.sourceStartSample = entry.sourceStartSample;
        row.sourceEndSample = entry.sourceEndSample;
        row.spectralCentroidHz = entry.spectralCentroidHz;
        row.f0Hz = entry.f0Hz;
        row.rms = entry.rms;
        row.name = entry.displayName;
        row.tags = entry.tags;
        table.rows.push_back(std::move(row));
    }
    return table;
}

void applyCycleTable(LibraryIndex &index, const std::string &groupId, const library::CycleTable &table)
{
    std::erase_if(index.entries, [&groupId](const LibraryIndexEntry &entry) { return entry.groupId == groupId; });
    appendGroupEntries(index.entries, index.root, groupId, table);
    std::sort(index.entries.begin(), index.entries.end(), entryOrder);
}

const LibraryIndexEntry *findLibraryEntry(const LibraryIndex &index, const std::string &key)
{
    const auto parts = library::parseCycleKey(key);
    if (!parts.has_value())
    {
        return nullptr;
    }
    LibraryIndexEntry probe;
    probe.groupId = parts->groupId;
    probe.cycleId = parts->cycleId;
    const auto found = std::lower_bound(index.entries.begin(), index.entries.end(), probe, entryOrder);
    if (found == index.entries.end() || found->groupId != probe.groupId || found->cycleId != probe.cycleId)
    {
        return nullptr;
    }
    return &(*found);
}

}
