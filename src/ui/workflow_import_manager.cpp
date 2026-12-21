// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/workflow_import_manager.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "core/constants.h"
#include "core/storage_utils.h"
#include "core/string_utils.h"

namespace david303ttl::wfcTTL::ui {

ImportSourcesResult WorkflowImportManager::importSources(const std::vector<std::filesystem::path>& paths,
                                                         const bool workerActive)
{
    if (workerActive)
    {
        busyDropFeedback_ = true;
        return ImportSourcesResult::BusyRejected;
    }

    busyDropFeedback_ = false;
    std::vector<std::filesystem::path> validPaths;
    validPaths.reserve(paths.size());
    for (const auto& path : paths)
    {
        if (isValidAudioPath(path))
        {
            validPaths.push_back(path);
        }
    }

    if (validPaths.empty())
    {
        return ImportSourcesResult::UnsupportedFormat;
    }

    activeSource_ = validPaths.front();
    pushRecentFile(activeSource_);
    queuedSources_.clear();
    for (size_t index = static_cast<size_t>(core::constants::kDefaultCycleIdOffset); index < validPaths.size(); ++index)
    {
        queuedSources_.push_back(validPaths[index]);
        pushRecentFile(validPaths[index]);
    }
    return ImportSourcesResult::Success;
}

ActivateQueuedSourceResult WorkflowImportManager::activateNextQueuedSource(const bool canActivate)
{
    if (!canActivate || queuedSources_.empty())
    {
        return ActivateQueuedSourceResult::NoChange;
    }

    const auto next = queuedSources_.front();
    queuedSources_.erase(queuedSources_.begin());
    if (next.empty())
    {
        return ActivateQueuedSourceResult::ConsumedEmpty;
    }

    activeSource_ = next;
    pushRecentFile(activeSource_);
    return ActivateQueuedSourceResult::Activated;
}

void WorkflowImportManager::clearSourceState() noexcept
{
    activeSource_.clear();
    queuedSources_.clear();
}

void WorkflowImportManager::restoreSourceState(std::filesystem::path activeSource,
                                               std::vector<std::filesystem::path> queuedSources) noexcept
{
    activeSource_ = std::move(activeSource);
    queuedSources_ = std::move(queuedSources);
}

void WorkflowImportManager::clearBusyDropFeedback() noexcept
{
    busyDropFeedback_ = false;
}

void WorkflowImportManager::removeRecentFile(const std::filesystem::path& path)
{
    recentFiles_.erase(std::remove_if(recentFiles_.begin(), recentFiles_.end(),
                                      [&path](const RecentFileEntry& entry) {
                                          return entry.path == path;
                                      }),
                       recentFiles_.end());
}

void WorkflowImportManager::markRecentFileAvailable(const std::filesystem::path& path, const bool available)
{
    auto it = std::find_if(recentFiles_.begin(), recentFiles_.end(),
                           [&path](const RecentFileEntry& entry) { return entry.path == path; });
    if (it != recentFiles_.end())
    {
        it->available = available;
    }
}

void WorkflowImportManager::restoreRecentFiles(const std::vector<std::filesystem::path>& paths,
                                               const bool workerActive)
{
    if (workerActive)
    {
        return;
    }

    recentFiles_.clear();
    for (const auto& path : paths)
    {
        if (path.empty())
        {
            continue;
        }
        removeRecentFile(path);
        recentFiles_.push_back(RecentFileEntry{path, true});
        if (recentFiles_.size() > static_cast<size_t>(core::constants::kUiRecentFilesLimit))
        {
            recentFiles_.resize(static_cast<size_t>(core::constants::kUiRecentFilesLimit));
            break;
        }
    }
}

const std::filesystem::path& WorkflowImportManager::activeSource() const noexcept { return activeSource_; }
const std::vector<std::filesystem::path>& WorkflowImportManager::queuedSources() const noexcept { return queuedSources_; }
const std::vector<RecentFileEntry>& WorkflowImportManager::recentFiles() const noexcept { return recentFiles_; }
bool WorkflowImportManager::hasBusyDropFeedback() const noexcept { return busyDropFeedback_; }

bool WorkflowImportManager::isValidAudioPath(const std::filesystem::path& path) const
{
    const auto fileName = core::toLowerAscii(core::storage::pathToUtf8(path.filename()));
    return std::any_of(core::constants::kImportAudioExtensions.begin(),
                       core::constants::kImportAudioExtensions.end(),
                       [&fileName](const std::string_view extension) { return fileName.ends_with(extension); });
}

void WorkflowImportManager::pushRecentFile(const std::filesystem::path& path)
{
    removeRecentFile(path);
    recentFiles_.insert(recentFiles_.begin(), RecentFileEntry{path, true});
    if (recentFiles_.size() > static_cast<size_t>(core::constants::kUiRecentFilesLimit))
    {
        recentFiles_.resize(static_cast<size_t>(core::constants::kUiRecentFilesLimit));
    }
}

}
