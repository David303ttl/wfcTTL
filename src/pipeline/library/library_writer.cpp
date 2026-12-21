// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/library/library_writer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <random>
#include <sstream>
#include <system_error>
#include <unordered_map>

#include "core/error.h"
#include "core/storage_utils.h"
#include "pipeline/library/library_writer_internal.h"
#include "pipeline/library_index.h"

namespace david303ttl::wfcTTL::pipeline::library
{

namespace
{

using core::ErrorCode;

constexpr int kGroupIdHexDigits = 10;
constexpr int kGroupIdAttempts = 64;
constexpr std::uint16_t kWavFormatIeeeFloat = 3U;
constexpr std::uint16_t kWavMonoChannels = 1U;
constexpr std::uint16_t kFloatBitsPerSample = 32U;
constexpr std::uint32_t kFloatBytesPerSample = 4U;
constexpr std::uint32_t kFmtChunkSize = 18U;
constexpr std::uint32_t kFactChunkSize = 4U;
constexpr std::uint32_t kChunkHeaderSize = 8U;
constexpr std::uint32_t kWaveTagSize = 4U;
constexpr std::uint16_t kFmtExtensionSize = 0U;
constexpr char kStagingDirectoryName[] = ".wfc_save_staging";

void writeU32(std::ostream &stream, const std::uint32_t value)
{
    const std::array<char, 4> bytes{static_cast<char>(value & 0xFFU), static_cast<char>((value >> 8U) & 0xFFU),
                                    static_cast<char>((value >> 16U) & 0xFFU),
                                    static_cast<char>((value >> 24U) & 0xFFU)};
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

void writeU16(std::ostream &stream, const std::uint16_t value)
{
    const std::array<char, 2> bytes{static_cast<char>(value & 0xFFU), static_cast<char>((value >> 8U) & 0xFFU)};
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

[[nodiscard]] core::Error discardPartialFloatWav(std::ofstream &stream, const std::filesystem::path &path)
{
    if (stream.is_open())
    {
        stream.close();
    }
    std::error_code removeError;
    static_cast<void>(std::filesystem::remove(path, removeError));
    return core::makeError(ErrorCode::StorageCommitFailed);
}

[[nodiscard]] const CycleRow *findRowBySpan(const CycleTable &table, const CycleToSave &cycle)
{
    const auto found = std::find_if(table.rows.begin(), table.rows.end(), [&cycle](const CycleRow &row) {
        return row.sourceStartSample == cycle.sourceStartSample && row.sourceEndSample == cycle.sourceEndSample;
    });
    return found != table.rows.end() ? &(*found) : nullptr;
}

[[nodiscard]] bool idTaken(const CycleTable &table, const int cycleId)
{
    return std::any_of(table.rows.begin(), table.rows.end(),
                       [cycleId](const CycleRow &row) { return row.id == cycleId; });
}

[[nodiscard]] int nextFreeId(const CycleTable &table)
{
    int maxId = 0;
    for (const auto &row : table.rows)
    {
        maxId = std::max(maxId, row.id);
    }
    return maxId + 1;
}

}

core::Result<std::string> makeGroupId(const std::filesystem::path &libraryRoot)
{
    if (libraryRoot.empty())
    {
        return core::makeError(ErrorCode::InvalidArgument);
    }
    std::error_code rootError;
    const auto rootType = std::filesystem::status(libraryRoot, rootError).type();
    if (rootType != std::filesystem::file_type::directory && rootType != std::filesystem::file_type::not_found)
    {
        return core::makeError(ErrorCode::StorageCommitFailed);
    }
    std::random_device device;
    std::mt19937_64 generator((static_cast<std::uint64_t>(device()) << 32U) ^ device());
    std::uniform_int_distribution<std::uint64_t> digits(0, (std::uint64_t{1} << (4 * kGroupIdHexDigits)) - 1U);
    std::string candidate;
    for (int attempt = 0; attempt < kGroupIdAttempts; ++attempt)
    {
        std::ostringstream stream;
        stream << std::hex << std::setw(kGroupIdHexDigits) << std::setfill('0') << digits(generator);
        candidate = stream.str();
        std::error_code ec;
        const auto candidateExists = std::filesystem::exists(libraryRoot / core::storage::pathFromUtf8(candidate), ec);
        if (ec)
        {
            return core::makeError(ErrorCode::StorageCommitFailed);
        }
        if (!candidateExists)
        {
            return candidate;
        }
    }
    return core::Error{ErrorCode::StorageCommitFailed, "Could not allocate an unused library group ID."};
}

core::Result<void> writeFloatWav(const std::filesystem::path &path, const std::vector<float> &samples,
                                   const int sampleRate)
{
    if (sampleRate <= 0 ||
        sampleRate > static_cast<int>(std::numeric_limits<std::uint32_t>::max() / kFloatBytesPerSample) ||
        samples.empty() ||
        samples.size() > (std::numeric_limits<std::uint32_t>::max() / kFloatBytesPerSample) - 64U)
    {
        return core::makeError(ErrorCode::StorageCommitFailed);
    }
    if (!std::all_of(samples.begin(), samples.end(), [](const float sample) { return std::isfinite(sample); }))
    {
        return core::makeError(ErrorCode::StorageCommitFailed);
    }

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open())
    {
        return core::makeError(ErrorCode::StorageCommitFailed);
    }

    const auto sampleCount = static_cast<std::uint32_t>(samples.size());
    const auto dataBytes = sampleCount * kFloatBytesPerSample;
    const auto riffSize = kWaveTagSize + (kChunkHeaderSize + kFmtChunkSize) + (kChunkHeaderSize + kFactChunkSize) +
                          (kChunkHeaderSize + dataBytes);

    stream.write("RIFF", 4);
    writeU32(stream, riffSize);
    stream.write("WAVE", 4);
    stream.write("fmt ", 4);
    writeU32(stream, kFmtChunkSize);
    writeU16(stream, kWavFormatIeeeFloat);
    writeU16(stream, kWavMonoChannels);
    writeU32(stream, static_cast<std::uint32_t>(sampleRate));
    writeU32(stream, static_cast<std::uint32_t>(sampleRate) * kFloatBytesPerSample);
    writeU16(stream, static_cast<std::uint16_t>(kFloatBytesPerSample));
    writeU16(stream, kFloatBitsPerSample);
    writeU16(stream, kFmtExtensionSize);
    stream.write("fact", 4);
    writeU32(stream, kFactChunkSize);
    writeU32(stream, sampleCount);
    stream.write("data", 4);
    writeU32(stream, dataBytes);
    for (const auto sample : samples)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &sample, sizeof(bits));
        writeU32(stream, bits);
    }

    stream.flush();
    if (!stream.good())
    {
        return discardPartialFloatWav(stream, path);
    }
    stream.close();
    if (!stream)
    {
        return discardPartialFloatWav(stream, path);
    }
    return {};
}

core::Result<SaveCyclesResult> saveCycles(const SaveCyclesRequest &request, const CancellationToken &cancelToken)
{
    if (request.libraryRoot.empty() || !isValidGroupId(request.groupId) || request.sampleRate <= 0 ||
        request.cycles.empty())
    {
        return core::makeError(ErrorCode::InvalidArgument);
    }
    if (cancelToken.isCancelled())
    {
        return core::makeError(ErrorCode::OperationCancelled);
    }

    const auto groupLock = detail::lockGroupForWriting(request.libraryRoot, request.groupId);
    if (!groupLock)
    {
        return groupLock.error();
    }

    const auto groupDir = request.libraryRoot / core::storage::pathFromUtf8(request.groupId);
    std::error_code ec;
    const auto groupDirExists = std::filesystem::exists(groupDir, ec);
    if (ec)
    {
        return core::makeError(ErrorCode::StorageCommitFailed);
    }
    const auto ensure = core::storage::ensureDirectory(groupDir, ErrorCode::StorageCommitFailed);
    if (!ensure)
    {
        return ensure.error();
    }
    const auto cleanupNewGroupDirectory = [&]() {
        if (groupDirExists)
        {
            return core::Result<void>{};
        }
        std::error_code removeError;
        static_cast<void>(std::filesystem::remove(groupDir, removeError));
        return removeError ? core::Result<void>{core::makeError(ErrorCode::StorageCommitFailed)}
                           : core::Result<void>{};
    };

    SaveCyclesResult result;
    const auto cycleTableExists = std::filesystem::exists(groupDir / kCycleTableFileName, ec);
    if (ec)
    {
        const auto cleanup = cleanupNewGroupDirectory();
        return cleanup ? core::Result<SaveCyclesResult>{core::makeError(ErrorCode::StorageCommitFailed)}
                       : core::Result<SaveCyclesResult>{cleanup.error()};
    }
    if (cycleTableExists)
    {
        auto existing = readCycleTable(groupDir);
        if (!existing)
        {
            const auto cleanup = cleanupNewGroupDirectory();
            return cleanup ? core::Result<SaveCyclesResult>{existing.error()}
                           : core::Result<SaveCyclesResult>{cleanup.error()};
        }
        result.table = std::move(existing.value());
    }
    else
    {
        result.table.collectionName = request.collectionName.empty()
                                          ? core::storage::pathToUtf8(core::storage::pathFromUtf8(request.sourceFile).stem())
                                          : request.collectionName;
        if (result.table.collectionName.empty())
        {
            result.table.collectionName = request.groupId;
        }
    }

    const auto stagingDir = groupDir / core::storage::pathFromUtf8(kStagingDirectoryName);
    const auto removeOldStaging = core::storage::removeIfExists(stagingDir, ErrorCode::StorageCommitFailed);
    if (!removeOldStaging)
    {
        const auto cleanup = cleanupNewGroupDirectory();
        return cleanup ? core::Result<SaveCyclesResult>{removeOldStaging.error()}
                       : core::Result<SaveCyclesResult>{cleanup.error()};
    }
    const auto ensureStaging = core::storage::ensureDirectory(stagingDir, ErrorCode::StorageCommitFailed);
    if (!ensureStaging)
    {
        const auto cleanup = cleanupNewGroupDirectory();
        return cleanup ? core::Result<SaveCyclesResult>{ensureStaging.error()}
                       : core::Result<SaveCyclesResult>{cleanup.error()};
    }

    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> pendingFiles;
    std::vector<std::filesystem::path> committedFiles;
    const auto cleanupStaging = [&]() {
        bool removedCommittedFiles = true;
        for (const auto &path : committedFiles)
        {
            std::error_code removeError;
            static_cast<void>(std::filesystem::remove(path, removeError));
            removedCommittedFiles = removedCommittedFiles && !removeError;
        }
        const auto removedStaging =
            core::storage::removeIfExists(stagingDir, ErrorCode::StorageCommitFailed);
        const auto removedGroupDirectory = cleanupNewGroupDirectory();
        if (!removedCommittedFiles || !removedGroupDirectory)
        {
            return core::Result<void>{core::makeError(ErrorCode::StorageCommitFailed)};
        }
        return removedStaging;
    };
    const auto fail = [&](const core::Error &error) -> core::Result<SaveCyclesResult> {
        const auto cleanup = cleanupStaging();
        return cleanup ? core::Result<SaveCyclesResult>{error}
                       : core::Result<SaveCyclesResult>{cleanup.error()};
    };

    for (const auto &cycle : request.cycles)
    {
        if (cancelToken.isCancelled())
        {
            return fail(core::makeError(ErrorCode::OperationCancelled));
        }
        if (cycle.sourceEndSample <= cycle.sourceStartSample || cycle.samples.empty())
        {
            return fail(core::makeError(ErrorCode::InvalidArgument));
        }
        if (findRowBySpan(result.table, cycle) != nullptr)
        {
            ++result.unchangedCount;
            continue;
        }

        const auto id = cycle.cycleId > 0 && !idTaken(result.table, cycle.cycleId) ? cycle.cycleId
                                                                                   : nextFreeId(result.table);
        const auto finalPath = groupDir / cycleWavFileName(id);
        ec.clear();
        if (std::filesystem::exists(finalPath, ec) || ec)
        {
            return fail(core::Error{ErrorCode::StorageCommitFailed,
                                    "A cycle audio file already exists without a matching cycle table entry."});
        }
        const auto stagingPath = stagingDir / cycleWavFileName(id);
        const auto wav = writeFloatWav(stagingPath, cycle.samples, request.sampleRate);
        if (!wav)
        {
            return fail(wav.error());
        }
        pendingFiles.emplace_back(stagingPath, finalPath);

        CycleRow row;
        row.sourceFile = request.sourceFile;
        row.sampleRate = request.sampleRate;
        row.id = id;
        row.sourceStartSample = cycle.sourceStartSample;
        row.sourceEndSample = cycle.sourceEndSample;
        row.spectralCentroidHz = cycle.spectralCentroidHz;
        row.f0Hz = cycle.f0Hz;
        row.rms = cycle.rms;
        result.table.rows.push_back(std::move(row));
        ++result.savedCount;
    }

    std::sort(result.table.rows.begin(), result.table.rows.end(),
              [](const CycleRow &lhs, const CycleRow &rhs) { return lhs.id < rhs.id; });
    if (result.savedCount > 0)
    {
        if (cancelToken.isCancelled())
        {
            return fail(core::makeError(ErrorCode::OperationCancelled));
        }
        for (const auto &[stagingPath, finalPath] : pendingFiles)
        {
            if (cancelToken.isCancelled())
            {
                return fail(core::makeError(ErrorCode::OperationCancelled));
            }
            ec.clear();
            std::filesystem::rename(stagingPath, finalPath, ec);
            if (ec)
            {
                return fail(core::makeError(ErrorCode::StorageCommitFailed));
            }
            committedFiles.push_back(finalPath);
        }
    }
    const auto removeEmptyStaging = core::storage::removeIfExists(stagingDir, ErrorCode::StorageCommitFailed);
    if (!removeEmptyStaging)
    {
        return fail(removeEmptyStaging.error());
    }
    if (result.savedCount > 0)
    {
        if (cancelToken.isCancelled())
        {
            return fail(core::makeError(ErrorCode::OperationCancelled));
        }
        const auto write = writeCycleTable(groupDir, result.table);
        if (!write)
        {
            return fail(write.error());
        }
    }
    return result;
}

core::Result<CycleTable> renameCycles(const std::filesystem::path &libraryRoot, const std::string &groupId,
                                     CycleTable table, const std::vector<std::pair<int, std::string>> &names)
{
    if (libraryRoot.empty() || !isValidGroupId(groupId) || names.empty())
        return core::makeError(ErrorCode::InvalidArgument);
    std::unordered_map<int, std::string> pending;
    for (const auto &[id, name] : names)
    {
        if (!pending.emplace(id, name).second)
            return core::makeError(ErrorCode::InvalidArgument);
    }
    for (auto &row : table.rows)
    {
        const auto found = pending.find(row.id);
        if (found != pending.end())
        {
            row.name = std::move(found->second);
            pending.erase(found);
        }
    }
    if (!pending.empty()) return core::makeError(ErrorCode::InvalidArgument);
    const auto groupLock = detail::lockGroupForWriting(libraryRoot, groupId);
    if (!groupLock)
    {
        return groupLock.error();
    }
    const auto write = writeCycleTable(libraryRoot / core::storage::pathFromUtf8(groupId), table);
    if (!write)
        return write.error();
    return table;
}

core::Result<CycleTable> updateCycleMetadata(const std::filesystem::path &libraryRoot, const std::string &groupId,
                                             CycleTable table, const int cycleId, std::string name,
                                             std::vector<std::string> tags)
{
    if (libraryRoot.empty() || !isValidGroupId(groupId))
    {
        return core::makeError(ErrorCode::InvalidArgument);
    }
    const auto row = std::find_if(table.rows.begin(), table.rows.end(),
                                  [cycleId](const CycleRow &candidate) { return candidate.id == cycleId; });
    if (row == table.rows.end())
    {
        return core::makeError(ErrorCode::InvalidArgument);
    }
    row->name = std::move(name);
    row->tags = std::move(tags);

    const auto groupLock = detail::lockGroupForWriting(libraryRoot, groupId);
    if (!groupLock)
    {
        return groupLock.error();
    }
    const auto write = writeCycleTable(libraryRoot / core::storage::pathFromUtf8(groupId), table);
    if (!write)
    {
        return write.error();
    }
    return table;
}

}
