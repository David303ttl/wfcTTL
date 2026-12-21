// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_LIBRARY_WRITER_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_LIBRARY_WRITER_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "core/result.h"
#include "pipeline/library/cycle_table.h"

namespace david303ttl::wfcTTL::pipeline
{
class CancellationToken;
}

namespace david303ttl::wfcTTL::pipeline::library
{

struct CycleToSave
{
    int cycleId{0};
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float rms{0.0f};
    std::vector<float> samples;
};

struct SaveCyclesRequest
{
    std::filesystem::path libraryRoot;
    std::string groupId;
    std::string sourceFile;
    int sampleRate{0};
    std::vector<CycleToSave> cycles;
    std::string collectionName;
};

struct SaveCyclesResult
{
    CycleTable table;
    int savedCount{0};
    int unchangedCount{0};
};

[[nodiscard]] core::Result<std::string> makeGroupId(const std::filesystem::path &libraryRoot);

[[nodiscard]] core::Result<SaveCyclesResult> saveCycles(const SaveCyclesRequest &request,
                                                        const CancellationToken &cancelToken);

[[nodiscard]] core::Result<CycleTable> updateCycleMetadata(const std::filesystem::path &libraryRoot,
                                                           const std::string &groupId, CycleTable table,
                                                           int cycleId, std::string name,
                                                           std::vector<std::string> tags);

[[nodiscard]] core::Result<CycleTable> renameCycles(const std::filesystem::path &libraryRoot,
                                                    const std::string &groupId, CycleTable table,
                                                    const std::vector<std::pair<int, std::string>> &names);

[[nodiscard]] core::Result<void> writeFloatWav(const std::filesystem::path &path,
                                               const std::vector<float> &samples, int sampleRate);

}

#endif
