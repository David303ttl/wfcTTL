// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_INDEX_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_INDEX_H

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "pipeline/library/batch_operation_reporting.h"
#include "pipeline/library/cycle_table.h"
#include "pipeline/library/indexer.h"

namespace david303ttl::wfcTTL::pipeline {

struct LibraryIndexEntry
{
    std::string collectionName;
    std::string stableCycleKey;
    std::string groupId;
    std::string sourceFile;
    int sampleRate{0};
    int cycleId{0};
    std::filesystem::path wavPath;
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float rms{0.0f};
    std::string displayName;
    std::vector<std::string> tags;
};

struct LibraryIndex
{
    std::filesystem::path root;
    std::vector<LibraryIndexEntry> entries;
    std::vector<std::string> warnings;
};

[[nodiscard]] library::CycleTable cycleTableForGroup(const LibraryIndex &index, const std::string &groupId);

void applyCycleTable(LibraryIndex &index, const std::string &groupId, const library::CycleTable &table);

[[nodiscard]] const LibraryIndexEntry *findLibraryEntry(const LibraryIndex &index, const std::string &key);

class CancellationToken
{
  public:
    CancellationToken() = default;

    void cancel()
    {
        cancelled_.store(true, std::memory_order_release);
    }

    [[nodiscard]] bool isCancelled() const
    {
        return cancelled_.load(std::memory_order_acquire);
    }

    void reset()
    {
        cancelled_.store(false, std::memory_order_release);
    }

  private:
    std::atomic<bool> cancelled_{false};
};

}

#endif
