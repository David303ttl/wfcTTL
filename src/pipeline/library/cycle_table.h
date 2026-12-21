// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_CYCLE_TABLE_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_CYCLE_TABLE_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/result.h"

namespace david303ttl::wfcTTL::pipeline::library
{

inline constexpr wchar_t kCycleTableFileName[] = L"cycles.json";
inline constexpr char kCycleKeySeparator = '/';

struct CycleRow
{
    int id{0};
    std::int64_t sourceStartSample{0};
    std::int64_t sourceEndSample{0};
    float spectralCentroidHz{0.0f};
    float f0Hz{0.0f};
    float rms{0.0f};
    std::string name;
    std::vector<std::string> tags;
    std::string sourceFile;
    int sampleRate{0};
};

struct CycleTable
{
    std::string collectionName;
    std::vector<CycleRow> rows;
};

[[nodiscard]] bool isValidGroupId(std::string_view groupId);

[[nodiscard]] std::string cycleKey(std::string_view groupId, int cycleId);

struct CycleKeyParts
{
    std::string groupId;
    int cycleId{0};
};

[[nodiscard]] std::optional<CycleKeyParts> parseCycleKey(std::string_view key);

[[nodiscard]] std::filesystem::path cycleWavFileName(int cycleId);

[[nodiscard]] std::string serializeCycleTable(const CycleTable &table);
[[nodiscard]] core::Result<CycleTable> parseCycleTable(const std::string &json);

[[nodiscard]] core::Result<CycleTable> readCycleTable(const std::filesystem::path &groupDir);
[[nodiscard]] core::Result<void> writeCycleTable(const std::filesystem::path &groupDir, const CycleTable &table);

}

#endif
