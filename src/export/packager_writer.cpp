// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/packager_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <climits>
#include <fstream>
#include <iomanip>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>
#include <set>
#include <map>
#include <system_error>
#include <utility>

#include "core/constants.h"
#include "core/error.h"
#include "core/storage_utils.h"
#include "core/string_utils.h"
#include "pipeline/library/cycle_table.h"

namespace david303ttl::wfcTTL::exporting {

namespace {

using core::ErrorCode;

constexpr uint32_t kDitherSeed = 0x7f4a7c15U;
constexpr float kInt16Scale = 32767.0f;
constexpr uint32_t kRngUnitFloatFractionBits = 24U;
constexpr uint32_t kRngUnitFloatScale = uint32_t{1} << kRngUnitFloatFractionBits;
constexpr uint32_t kRngUnitFloatMask = kRngUnitFloatScale - 1U;
constexpr int kXorShiftA = 13;
constexpr int kXorShiftB = 17;
constexpr int kXorShiftC = 5;
constexpr int kChainFileIndexWidth = 3;
constexpr int kCycleFileIndexWidth = 6;
constexpr int kFirstChainIndex = 1;
constexpr uint32_t kRiffBaseHeaderSize = 36U;
constexpr uint32_t kWavFmtChunkSize = 16U;
constexpr uint16_t kWavPcmAudioFormat = 1U;
constexpr uint32_t kByteShift8 = 8U;
constexpr uint32_t kByteShift16 = 16U;
constexpr uint32_t kByteShift24 = 24U;
constexpr size_t kUint32ByteWidth = 4U;
constexpr size_t kUint16ByteWidth = 2U;
constexpr std::streamsize kWavChunkTagSize = 4;
constexpr float kMinNormalizedSample = -1.0f;
constexpr float kMaxNormalizedSample = 1.0f;
constexpr uint32_t kMaxWavDataBytes = std::numeric_limits<uint32_t>::max() - kRiffBaseHeaderSize;

struct DeterministicRng
{
    explicit DeterministicRng(const uint32_t seed) : state(seed) {}

    [[nodiscard]] uint32_t nextU32() noexcept
    {
        state ^= state << kXorShiftA;
        state ^= state >> kXorShiftB;
        state ^= state << kXorShiftC;
        return state;
    }

    [[nodiscard]] float nextUnitFloat() noexcept
    {
        return static_cast<float>(nextU32() & kRngUnitFloatMask) /
               static_cast<float>(kRngUnitFloatScale);
    }

    uint32_t state{1U};
};

void writeLittleEndian(std::ostream &stream, const uint32_t value)
{
    const std::array<char, kUint32ByteWidth> bytes{
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> kByteShift8) & 0xFFU),
        static_cast<char>((value >> kByteShift16) & 0xFFU),
        static_cast<char>((value >> kByteShift24) & 0xFFU)};
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

void writeLittleEndian16(std::ostream &stream, const uint16_t value)
{
    const std::array<char, kUint16ByteWidth> bytes{
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> kByteShift8) & 0xFFU)};
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

[[nodiscard]] core::Error discardPartialWav(std::ofstream &stream, const std::filesystem::path &path)
{
    if (stream.is_open())
    {
        stream.close();
    }
    std::error_code removeError;
    static_cast<void>(std::filesystem::remove(path, removeError));
    return removeError ? core::makeError(ErrorCode::StorageCommitFailed)
                       : core::makeError(ErrorCode::ExportWriteFailed);
}

[[nodiscard]] int16_t floatToInt16(const float sample, DeterministicRng &rng,
                                   const DitherMode ditherMode)
{
    const auto dither = ditherMode == DitherMode::Tpdf
                            ? (rng.nextUnitFloat() - rng.nextUnitFloat()) / kInt16Scale
                            : 0.0f;
    const auto clamped = std::clamp(sample + dither, kMinNormalizedSample, kMaxNormalizedSample);
    auto scaled = static_cast<int>(std::lround(clamped * kInt16Scale));
    scaled = std::clamp(scaled,
                        static_cast<int>(std::numeric_limits<int16_t>::min()),
                        static_cast<int>(std::numeric_limits<int16_t>::max()));
    return static_cast<int16_t>(scaled);
}

}

[[nodiscard]] std::string framePrefix(const int frameLength)
{
    const auto note = core::constants::tunedNote(frameLength);
    return note.empty() ? "len" + std::to_string(frameLength) : core::toLowerAscii(note);
}

[[nodiscard]] std::filesystem::path chainFileName(const int frameLength, const int targetCount, const int chainIndex)
{
    std::ostringstream stream;
    stream << framePrefix(frameLength) << '_' << targetCount << '_' << std::setw(kChainFileIndexWidth)
           << std::setfill('0') << chainIndex << core::constants::kFileExtensionWav;
    return core::storage::pathFromUtf8(stream.str());
}

[[nodiscard]] core::Result<std::filesystem::path> targetLengthCycleFileName(
    const CycleInput &cycle, const std::string &filenameTemplate, const std::string &exportId)
{
    std::ostringstream id;
    id << std::setw(kCycleFileIndexWidth) << std::setfill('0') << cycle.cycleId;
    std::string group;
    if (const auto key = pipeline::library::parseCycleKey(cycle.libraryKey); key.has_value())
        group = key->groupId + '_';
    std::string stem;
    for (size_t pos = 0; pos < filenameTemplate.size();)
    {
        if (filenameTemplate.compare(pos, 4, "{id}") == 0) { stem += id.str(); pos += 4; }
        else if (filenameTemplate.compare(pos, 7, "{group}") == 0) { stem += group; pos += 7; }
        else if (filenameTemplate.compare(pos, 8, "{export}") == 0) { stem += exportId; pos += 8; }
        else if (filenameTemplate[pos] == '{' || filenameTemplate[pos] == '}')
            return core::Error{ErrorCode::InvalidArgument, "Invalid cycle filename template: use {export}, {group}, and {id}."};
        else stem += filenameTemplate[pos++];
    }
    const auto name = stem + core::constants::kFileExtensionWav;
    if (stem.empty() || stem.size() > 200 || stem.back() == '.' || stem.back() == ' ' ||
        !core::storage::isValidFileName(name))
        return core::Error{ErrorCode::InvalidArgument, "Cycle filename template produces an invalid Windows filename."};
    return core::storage::pathFromUtf8(name);
}

[[nodiscard]] std::string tuningName(const int frameLength)
{
    const auto note = core::constants::tunedNote(frameLength);
    return note.empty() ? std::string{"unspecified"} : std::string{note};
}

[[nodiscard]] core::Result<void> writeWavFile(const std::filesystem::path &path,
                                              const std::vector<float> &samples,
                                              const PackagingConfig &config)
{
    if (samples.empty() || samples.size() > kMaxWavDataBytes / sizeof(int16_t) ||
        !std::all_of(samples.begin(), samples.end(), [](const float sample) { return std::isfinite(sample); }))
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open())
    {
        return core::makeError(ErrorCode::ExportWriteFailed);
    }

    const auto dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    const auto riffSize = kRiffBaseHeaderSize + dataBytes;
    constexpr auto kChannels = static_cast<uint16_t>(core::constants::kExportChannels);
    constexpr auto kBitDepth = static_cast<uint16_t>(core::constants::kExportBitDepth);
    constexpr auto kBlockAlign = static_cast<uint16_t>(kChannels * sizeof(int16_t));
    const auto byteRate = static_cast<uint32_t>(config.sampleRate * kBlockAlign);

    stream.write("RIFF", kWavChunkTagSize);
    writeLittleEndian(stream, riffSize);
    stream.write("WAVE", kWavChunkTagSize);

    stream.write("fmt ", kWavChunkTagSize);
    writeLittleEndian(stream, kWavFmtChunkSize);
    writeLittleEndian16(stream, kWavPcmAudioFormat);
    writeLittleEndian16(stream, kChannels);
    writeLittleEndian(stream, static_cast<uint32_t>(config.sampleRate));
    writeLittleEndian(stream, byteRate);
    writeLittleEndian16(stream, kBlockAlign);
    writeLittleEndian16(stream, kBitDepth);

    stream.write("data", kWavChunkTagSize);
    writeLittleEndian(stream, dataBytes);

    DeterministicRng rng(kDitherSeed);
    for (const auto sample : samples)
    {
        const auto pcm = floatToInt16(sample, rng, config.ditherMode);
        writeLittleEndian16(stream, static_cast<uint16_t>(pcm));
    }

    stream.flush();
    if (!stream.good())
    {
        return discardPartialWav(stream, path);
    }

    stream.close();
    if (!stream)
    {
        return discardPartialWav(stream, path);
    }

    return {};
}

[[nodiscard]] core::Result<ChainArtifactWriteOutcome> writeChainArtifacts(
    const ExportPlan &plan, const PackagingConfig &config,
    const std::vector<PreparedFrame> &preparedFrames,
    const pipeline::CancellationToken &cancelToken,
    pipeline::BatchOperationReporting::BatchOperationSummary &batchSummary)
{
    ChainArtifactWriteOutcome outcome;
    const auto chainCount = static_cast<size_t>(config.chainMultiplier);
    for (size_t chain = 0; chain < chainCount; ++chain)
    {
        if (cancelToken.isCancelled())
        {
            return core::makeError(ErrorCode::OperationCancelled);
        }

        std::vector<float> chainSamples;
        chainSamples.reserve(static_cast<size_t>(config.targetCount * config.frameLength));
        std::vector<int> chainIds;
        chainIds.reserve(static_cast<size_t>(config.targetCount));

        for (int frame = 0; frame < config.targetCount; ++frame)
        {
            const auto index = static_cast<size_t>(chain) * static_cast<size_t>(config.targetCount) +
                               static_cast<size_t>(frame);
            const auto &prepared = preparedFrames[index];
            chainSamples.insert(chainSamples.end(), prepared.samples.begin(), prepared.samples.end());
            chainIds.push_back(prepared.cycleId);
        }

        const auto fileName = chainFileName(config.frameLength, config.targetCount,
                                            static_cast<int>(chain) + kFirstChainIndex);
        const auto chainPath = plan.stagingDir / kChainsDirName / fileName;
        const auto writeChain = writeWavFile(chainPath, chainSamples, config);
        if (!writeChain)
        {
            if (writeChain.error().code == ErrorCode::StorageCommitFailed)
            {
                return writeChain.error();
            }
            ++batchSummary.failedFiles;
            batchSummary.results.push_back(
                {chainPath, pipeline::BatchOperationReporting::FileOperationStatus::FAILED,
                 std::string(core::toString(writeChain.error().code))});
            continue;
        }

        ++batchSummary.successfulFiles;
        batchSummary.results.push_back(
            {chainPath, pipeline::BatchOperationReporting::FileOperationStatus::SUCCESS, {}});

        outcome.chainFiles.push_back(chainPath);
        outcome.chainCycleIds.push_back(std::move(chainIds));
        outcome.chainRelativePaths.push_back(std::filesystem::path(kChainsDirName) / fileName);
        outcome.chainIndices.push_back(chain);
        outcome.bytesWritten += static_cast<uint64_t>(chainSamples.size() * sizeof(int16_t));
    }

    return outcome;
}

[[nodiscard]] core::Result<TargetLengthCycleWriteOutcome> writeTargetLengthCycles(
    const ExportPlan &plan, const PackagingConfig &config, const std::vector<CycleInput> &selectedCycles,
    const std::vector<PreparedFrame> &preparedFrames, const pipeline::CancellationToken &cancelToken,
    pipeline::BatchOperationReporting::BatchOperationSummary &batchSummary)
{
    TargetLengthCycleWriteOutcome outcome;
    const auto relativeDir = std::filesystem::path(kTargetLengthCyclesDirName) /
                             core::storage::pathFromUtf8("len" + std::to_string(config.frameLength));
    const auto ensureDir = core::storage::ensureDirectory(plan.stagingDir / relativeDir, ErrorCode::ExportWriteFailed);
    if (!ensureDir)
    {
        return ensureDir.error();
    }

    std::set<std::string> writtenCycles;
    std::map<std::string, std::string> writtenNames;
    const auto frameCount = std::min(preparedFrames.size(), selectedCycles.size());
    for (size_t index = 0; index < frameCount; ++index)
    {
        if (cancelToken.isCancelled())
        {
            return core::makeError(ErrorCode::OperationCancelled);
        }

        const auto &cycle = selectedCycles[index];
        const auto identity = cycle.libraryKey.empty() ? "analysis/" + std::to_string(cycle.cycleId) : cycle.libraryKey;
        if (!writtenCycles.insert(identity).second) continue;
        const auto name = targetLengthCycleFileName(cycle, config.cycleFilenameTemplate, plan.resolvedExportId);
        if (!name) return name.error();
        const auto fileName = name.value();
        const auto normalizedName = core::toLowerAscii(core::storage::pathToUtf8(fileName));
        if (!writtenNames.emplace(normalizedName, identity).second)
            return core::Error{ErrorCode::InvalidArgument, "Cycle filename template produces duplicate names; include {group} and {id}."};

        const auto relativePath = relativeDir / fileName;
        const auto path = plan.stagingDir / relativePath;
        std::error_code existsError;
        if (std::filesystem::exists(path, existsError) || existsError)
            return core::Error{ErrorCode::InvalidArgument, "Cycle filename template produces duplicate or inaccessible names."};
        const auto write = writeWavFile(path, preparedFrames[index].samples, config);
        if (!write)
        {
            if (write.error().code == ErrorCode::StorageCommitFailed)
            {
                return write.error();
            }
            ++batchSummary.failedFiles;
            batchSummary.results.push_back({path, pipeline::BatchOperationReporting::FileOperationStatus::FAILED,
                                            std::string(core::toString(write.error().code))});
            continue;
        }

        ++batchSummary.successfulFiles;
        batchSummary.results.push_back({path, pipeline::BatchOperationReporting::FileOperationStatus::SUCCESS, {}});
        outcome.files.push_back(path);
        outcome.relativePaths.push_back(relativePath);
        outcome.cycleIndices.push_back(index);
        outcome.bytesWritten += static_cast<uint64_t>(preparedFrames[index].samples.size() * sizeof(int16_t));
    }

    return outcome;
}

}
