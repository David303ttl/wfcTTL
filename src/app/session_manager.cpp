// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "app/session_manager.h"

#include <chrono>
#include <filesystem>
#include <iomanip>
#include <sstream>

#include "core/json.h"
#include "core/storage_utils.h"
#include "pipeline/library/library_writer.h"

namespace david303ttl::wfcTTL::app {

namespace {
constexpr wchar_t kRecoveryStateFileName[] = L"session_recovery.json";
constexpr char kJsonCleanShutdownKey[] = "clean_shutdown";
constexpr char kJsonSnapshotKey[] = "snapshot";
constexpr char kJsonActiveSourceKey[] = "active_source";
constexpr char kJsonWorkingRegionKey[] = "working_region";
constexpr char kJsonChainRefsKey[] = "chain_refs";
constexpr char kJsonTargetFrameCountKey[] = "target_frame_count";
constexpr char kJsonFrameLengthKey[] = "frame_length";
constexpr char kJsonCurrentTabKey[] = "current_tab";
constexpr char kJsonTimestampUtcKey[] = "timestamp_utc";

[[nodiscard]] std::string nowIsoUtc()
{
    const auto now = std::chrono::system_clock::now();
    const auto timestamp = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &timestamp);
    std::ostringstream stream;
    stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return stream.str();
}
}

void SessionManager::reset() noexcept
{
    libraryGroupId_.clear();
    recoveryDiagnostic_.clear();
}

core::Result<std::string> SessionManager::ensureLibraryGroupId(const std::filesystem::path &libraryRoot)
{
    if (libraryGroupId_.empty())
    {
        const auto generatedId = pipeline::library::makeGroupId(libraryRoot);
        if (!generatedId)
        {
            return generatedId.error();
        }
        libraryGroupId_ = generatedId.value();
    }
    return libraryGroupId_;
}

bool SessionManager::beginRecoveryTracking(const std::filesystem::path &root)
{
    recoveryStatePath_ = root / kRecoveryStateFileName;
    latestRecoverySnapshot_.reset();
    uncleanShutdownDetected_ = false;
    recoveryDiagnostic_.clear();
    const auto loaded = loadRecoveryState();
    if (!loaded)
    {
        return false;
    }
    return writeRecoveryState(latestRecoverySnapshot_, false);
}

bool SessionManager::persistRecoverySnapshot(const RecoverySnapshot &snapshot)
{
    latestRecoverySnapshot_ = snapshot;
    if (latestRecoverySnapshot_->timestampUtc.empty())
    {
        latestRecoverySnapshot_->timestampUtc = nowIsoUtc();
    }
    return writeRecoveryState(latestRecoverySnapshot_, false);
}

void SessionManager::markCleanShutdown()
{
    static_cast<void>(writeRecoveryState(latestRecoverySnapshot_, true));
}

bool SessionManager::hasUncleanShutdown() const noexcept
{
    return uncleanShutdownDetected_;
}

const std::optional<RecoverySnapshot> &SessionManager::latestRecoverySnapshot() const noexcept
{
    return latestRecoverySnapshot_;
}

const std::string &SessionManager::recoveryDiagnostic() const noexcept
{
    return recoveryDiagnostic_;
}

std::filesystem::path SessionManager::recoveryStatePath() const noexcept
{
    return recoveryStatePath_;
}

bool SessionManager::writeRecoveryState(const std::optional<RecoverySnapshot> &snapshot, const bool cleanShutdown) const
{
    if (recoveryStatePath_.empty())
    {
        return false;
    }
    const auto ensureDir =
        core::storage::ensureDirectory(recoveryStatePath_.parent_path(), core::ErrorCode::StorageCommitFailed);
    if (!ensureDir)
    {
        return false;
    }

    auto root = core::json::makeObject();
    core::json::set(root, kJsonCleanShutdownKey, cleanShutdown);
    juce::var snapshotValue;
    if (snapshot.has_value())
    {
        auto workingRegion = snapshot->workingRegion;
        workingRegion.validateAndApplyDefaults();
        std::vector<juce::var> chainRefs;
        for (const auto &chainRef : snapshot->chainRefs)
        {
            chainRefs.push_back(core::json::text(chainRef));
        }
        snapshotValue = core::json::makeObject();
        core::json::set(snapshotValue, kJsonActiveSourceKey,
                        core::json::text(core::storage::pathToUtf8(snapshot->activeSource)));
        core::json::set(snapshotValue, kJsonWorkingRegionKey, workingRegion.toVar());
        core::json::set(snapshotValue, kJsonChainRefsKey, core::json::array(std::move(chainRefs)));
        core::json::set(snapshotValue, kJsonTargetFrameCountKey, snapshot->targetFrameCount);
        core::json::set(snapshotValue, kJsonFrameLengthKey, snapshot->frameLength);
        core::json::set(snapshotValue, kJsonCurrentTabKey, core::json::text(snapshot->currentTab));
        core::json::set(snapshotValue, kJsonTimestampUtcKey, core::json::text(snapshot->timestampUtc));
    }
    core::json::set(root, kJsonSnapshotKey, snapshotValue);

    return static_cast<bool>(
        core::storage::writeUtf8Atomically(recoveryStatePath_, core::json::writeDocument(root), core::ErrorCode::StorageCommitFailed));
}

bool SessionManager::loadRecoveryState()
{
    std::error_code ec;
    if (recoveryStatePath_.empty() || (!std::filesystem::exists(recoveryStatePath_, ec) && !ec))
    {
        return true;
    }

    const auto read = core::storage::readUtf8Text(recoveryStatePath_, core::ErrorCode::StorageCommitFailed);
    if (!read)
    {
        recoveryDiagnostic_ = std::string("Session recovery file could not be read: ") + read.error().message;
        return false;
    }
    const auto document = core::json::parseDocument(read.value());
    if (!document)
    {
        recoveryDiagnostic_ = std::string("Session recovery state was rejected and discarded. ") +
                              document.error().message;
        return true;
    }

    const core::json::Reader reader(document.value());
    const auto cleanShutdown = reader.boolean(kJsonCleanShutdownKey);
    std::optional<RecoverySnapshot> snapshot;
    if (!reader.isNull(kJsonSnapshotKey) && !reader.failed())
    {
        const auto fields = reader.object(kJsonSnapshotKey);
        snapshot = RecoverySnapshot{core::storage::pathFromUtf8(fields.text(kJsonActiveSourceKey)),
                                    ui::WorkingRegionSnapshot::read(fields.object(kJsonWorkingRegionKey)),
                                    fields.texts(kJsonChainRefsKey),
                                    fields.integer(kJsonTargetFrameCountKey),
                                    fields.integer(kJsonFrameLengthKey),
                                    fields.text(kJsonCurrentTabKey),
                                    fields.text(kJsonTimestampUtcKey)};
    }
    if (reader.failed())
    {
        recoveryDiagnostic_ = "Session recovery state was rejected and discarded: " + reader.error();
        return true;
    }

    uncleanShutdownDetected_ = !cleanShutdown;
    latestRecoverySnapshot_ = std::move(snapshot);
    return true;
}

}
