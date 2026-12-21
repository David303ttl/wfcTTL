// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_MANAGER_H

#include <filesystem>
#include <vector>

#include "ui/workflow_import_types.h"

namespace david303ttl::wfcTTL::ui {

enum class ImportSourcesResult
{
    Success,
    BusyRejected,
    UnsupportedFormat
};

enum class ActivateQueuedSourceResult
{
    NoChange,
    Activated,
    ConsumedEmpty
};

class WorkflowImportManager
{
  public:
    [[nodiscard]] ImportSourcesResult importSources(const std::vector<std::filesystem::path>& paths,
                                                    bool workerActive);
    [[nodiscard]] ActivateQueuedSourceResult activateNextQueuedSource(bool canActivate);
    void clearSourceState() noexcept;
    void restoreSourceState(std::filesystem::path activeSource,
                            std::vector<std::filesystem::path> queuedSources) noexcept;
    void clearBusyDropFeedback() noexcept;
    void removeRecentFile(const std::filesystem::path& path);
    void markRecentFileAvailable(const std::filesystem::path& path, bool available);
    void restoreRecentFiles(const std::vector<std::filesystem::path>& paths, bool workerActive);

    [[nodiscard]] const std::filesystem::path& activeSource() const noexcept;
    [[nodiscard]] const std::vector<std::filesystem::path>& queuedSources() const noexcept;
    [[nodiscard]] const std::vector<RecentFileEntry>& recentFiles() const noexcept;
    [[nodiscard]] bool hasBusyDropFeedback() const noexcept;

  private:
    [[nodiscard]] bool isValidAudioPath(const std::filesystem::path& path) const;
    void pushRecentFile(const std::filesystem::path& path);

    std::filesystem::path activeSource_;
    std::vector<std::filesystem::path> queuedSources_;
    std::vector<RecentFileEntry> recentFiles_;
    bool busyDropFeedback_{false};
};

}

#endif
