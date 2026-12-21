// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/library/cycle_table.h"

#include <iomanip>
#include <set>
#include <sstream>

#include "core/error.h"
#include "core/json.h"
#include "core/numeric_utils.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::pipeline::library
{

namespace
{

using core::ErrorCode;

constexpr char kCollectionNameKey[] = "collection_name";
constexpr char kSourceFileKey[] = "source_file";
constexpr char kSampleRateKey[] = "sample_rate";
constexpr char kCyclesKey[] = "cycles";
constexpr char kIdKey[] = "id";
constexpr char kSourceStartKey[] = "source_start";
constexpr char kSourceEndKey[] = "source_end";
constexpr char kCentroidKey[] = "centroid";
constexpr char kF0Key[] = "f0";
constexpr char kRmsKey[] = "rms";
constexpr char kNameKey[] = "name";
constexpr char kTagsKey[] = "tags";
constexpr int kCycleFileIndexWidth = 6;
constexpr size_t kMaxGroupIdLength = 64U;
constexpr char kMalformedTableMessage[] =
    "cycles.json is malformed. Each row needs a unique positive id and a source span with start before end.";

[[nodiscard]] core::Error malformed()
{
    return core::Error{ErrorCode::UnsupportedFormat, kMalformedTableMessage};
}

}

bool isValidGroupId(const std::string_view groupId)
{
    return groupId.size() <= kMaxGroupIdLength && core::storage::isSafeGeneratedId(std::string(groupId));
}

std::string cycleKey(const std::string_view groupId, const int cycleId)
{
    std::string key(groupId);
    key += kCycleKeySeparator;
    key += std::to_string(cycleId);
    return key;
}

std::optional<CycleKeyParts> parseCycleKey(const std::string_view key)
{
    const auto separator = key.find(kCycleKeySeparator);
    if (separator == std::string_view::npos)
    {
        return std::nullopt;
    }
    const auto groupId = key.substr(0, separator);
    const auto idText = key.substr(separator + 1U);
    if (!isValidGroupId(groupId) || idText.empty())
    {
        return std::nullopt;
    }
    const auto cycleId = core::parseInteger<int>(idText, 1);
    if (!cycleId.has_value())
    {
        return std::nullopt;
    }
    return CycleKeyParts{std::string(groupId), *cycleId};
}

std::filesystem::path cycleWavFileName(const int cycleId)
{
    std::ostringstream stream;
    stream << "cycle_" << std::setw(kCycleFileIndexWidth) << std::setfill('0') << cycleId << ".wav";
    return core::storage::pathFromUtf8(stream.str());
}

std::string serializeCycleTable(const CycleTable &table)
{
    namespace json = core::json;
    std::vector<juce::var> rows;
    for (const auto &row : table.rows)
    {
        std::vector<juce::var> tags;
        for (const auto &tag : row.tags)
        {
            tags.push_back(json::text(tag));
        }
        auto item = json::makeObject();
        json::set(item, kIdKey, row.id);
        json::set(item, kSourceFileKey, json::text(row.sourceFile));
        json::set(item, kSampleRateKey, row.sampleRate);
        json::set(item, kSourceStartKey, static_cast<juce::int64>(row.sourceStartSample));
        json::set(item, kSourceEndKey, static_cast<juce::int64>(row.sourceEndSample));
        json::set(item, kCentroidKey, json::number(row.spectralCentroidHz));
        json::set(item, kF0Key, json::number(row.f0Hz));
        json::set(item, kRmsKey, json::number(row.rms));
        json::set(item, kNameKey, json::text(row.name));
        json::set(item, kTagsKey, json::array(std::move(tags)));
        rows.push_back(std::move(item));
    }
    auto root = json::makeObject();
    json::set(root, kCollectionNameKey, json::text(table.collectionName));
    json::set(root, kCyclesKey, json::array(std::move(rows)));
    return json::writeDocument(root);
}

core::Result<CycleTable> parseCycleTable(const std::string &text)
{
    const auto document = core::json::parseDocument(text);
    if (!document)
    {
        return document.error();
    }

    const core::json::Reader reader(document.value());
    CycleTable table;
    table.collectionName = juce::String::fromUTF8(reader.text(kCollectionNameKey).c_str()).trim().toStdString();
    std::set<int> seenIds;
    for (const auto &item : reader.objects(kCyclesKey))
    {
        CycleRow row;
        row.id = item.integer(kIdKey);
        row.sourceFile = item.text(kSourceFileKey);
        row.sampleRate = item.integer(kSampleRateKey);
        row.sourceStartSample = item.integer64(kSourceStartKey);
        row.sourceEndSample = item.integer64(kSourceEndKey);
        row.spectralCentroidHz = item.number(kCentroidKey);
        row.f0Hz = item.number(kF0Key);
        row.rms = item.number(kRmsKey);
        row.name = item.text(kNameKey);
        row.tags = item.texts(kTagsKey);
        if (!reader.failed() && (row.id < 1 || row.sampleRate <= 0 || row.sourceStartSample < 0 ||
                                 row.sourceEndSample <= row.sourceStartSample || !seenIds.insert(row.id).second))
        {
            return malformed();
        }
        table.rows.push_back(std::move(row));
    }
    if (reader.failed())
    {
        return malformed();
    }
    if (table.collectionName.empty())
    {
        return core::Error{ErrorCode::InvalidArgument, "Missing collection name. Save a new collection from Detect."};
    }
    return table;
}

core::Result<CycleTable> readCycleTable(const std::filesystem::path &groupDir)
{
    const auto text = core::storage::readUtf8Text(groupDir / kCycleTableFileName, ErrorCode::StorageCommitFailed);
    if (!text)
    {
        return text.error();
    }
    return parseCycleTable(text.value());
}

core::Result<void> writeCycleTable(const std::filesystem::path &groupDir, const CycleTable &table)
{
    return core::storage::writeUtf8Atomically(groupDir / kCycleTableFileName, serializeCycleTable(table),
                                              ErrorCode::StorageCommitFailed);
}

}
