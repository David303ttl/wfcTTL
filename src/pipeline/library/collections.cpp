// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/library/collections.h"

#include <utility>

#include "core/storage_utils.h"
#include "io/audio_file_loader.h"
#include "pipeline/library/library_writer_internal.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline::library {

CollectionMatches classifyCollections(std::span<const LibraryIndexEntry> entries, const float limit,
                                      const std::function<bool()> &cancelled)
{
    CollectionMatches result;
    selection::UniqueShapes shapes(limit);
    io::AudioFileLoader loader;
    for (const auto &entry : entries)
    {
        if (cancelled && cancelled())
        {
            return {};
        }
        const auto audio = loader.load(entry.wavPath, io::DecodePolicy::libraryCapped());
        if (!audio)
        {
            ++result.unreadable;
            continue;
        }
        const auto samples = audio.value().getMono();
        if (!samples || samples.value().empty())
        {
            ++result.unreadable;
            continue;
        }
        auto &keys = shapes.accept(samples.value(), cancelled) ? result.unique : result.rejected;
        keys.insert(entry.stableCycleKey);
    }
    return result;
}

core::Result<SaveCyclesResult> saveCollection(const std::filesystem::path &root, const std::string &groupId,
                                              const std::string &name, std::span<const LibraryIndexEntry> entries,
                                              const CancellationToken &cancel)
{
    using core::ErrorCode;
    if (root.empty() || !isValidGroupId(groupId) || name.empty() || entries.empty())
    {
        return core::makeError(ErrorCode::InvalidArgument);
    }
    const auto groupLock = detail::lockGroupForWriting(root, groupId);
    if (!groupLock)
    {
        return groupLock.error();
    }
    const auto destination = root / core::storage::pathFromUtf8(groupId);
    const auto staging = root / core::storage::pathFromUtf8("." + groupId + ".pending");
    const auto removeOldStaging = core::storage::removeIfExists(staging, core::ErrorCode::StorageCommitFailed);
    if (!removeOldStaging)
    {
        return removeOldStaging.error();
    }
    std::error_code ec;
    const auto destinationExists = std::filesystem::exists(destination, ec);
    if (ec)
    {
        return core::makeError(core::ErrorCode::StorageCommitFailed);
    }
    if (destinationExists)
    {
        return core::Error{core::ErrorCode::StorageCommitFailed, "The collection ID is already in use."};
    }
    if (!std::filesystem::create_directory(staging, ec))
    {
        return core::Error{ErrorCode::StorageCommitFailed, "Cannot create collection folder."};
    }
    struct Cleanup
    {
        std::filesystem::path folder;
        ~Cleanup()
        {
            if (!folder.empty())
            {
                std::error_code ignored;
                std::filesystem::remove_all(folder, ignored);
            }
        }
    } cleanup{staging};

    SaveCyclesResult result;
    result.table.collectionName = name;
    for (const auto &entry : entries)
    {
        if (cancel.isCancelled())
        {
            return core::makeError(ErrorCode::OperationCancelled);
        }
        const auto id = ++result.savedCount;
        if (!std::filesystem::copy_file(entry.wavPath, staging / cycleWavFileName(id), ec))
        {
            return core::Error{ErrorCode::StorageCommitFailed, "Cannot copy a library cycle. Check that the source WAV is available."};
        }
        result.table.rows.push_back({id, entry.sourceStartSample, entry.sourceEndSample, entry.spectralCentroidHz,
                                     entry.f0Hz, entry.rms, entry.displayName, entry.tags, entry.sourceFile,
                                     entry.sampleRate});
    }
    const auto written = writeCycleTable(staging, result.table);
    if (!written)
    {
        return written.error();
    }
    if (cancel.isCancelled())
    {
        return core::makeError(ErrorCode::OperationCancelled);
    }
    ec = core::storage::renameWithRetry(staging, destination);
    if (ec)
    {
        return core::Error{ErrorCode::StorageCommitFailed, "Cannot publish collection."};
    }
    cleanup.folder.clear();
    return result;
}

core::Result<CycleTable> renameCollection(const std::filesystem::path &root, const std::string &groupId,
                                          std::string name)
{
    if (root.empty() || !isValidGroupId(groupId) || name.empty())
    {
        return core::makeError(core::ErrorCode::InvalidArgument);
    }
    const auto groupLock = detail::lockGroupForWriting(root, groupId);
    if (!groupLock)
    {
        return groupLock.error();
    }
    const auto groupDir = root / core::storage::pathFromUtf8(groupId);
    auto table = readCycleTable(groupDir);
    if (!table)
    {
        return table.error();
    }
    table.value().collectionName = std::move(name);
    const auto written = writeCycleTable(groupDir, table.value());
    if (!written)
    {
        return written.error();
    }
    return table.value();
}
}
