// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_IMPORT_PORT_H

#include <filesystem>
#include <vector>

#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_import_types.h"
#include "ui/workflow_types.h"
#include "ui/workflow_viewport_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowImportPort
{
  public:
    virtual ~IWorkflowImportPort() = default;

    [[nodiscard]] virtual WorkflowTab currentTab() const noexcept = 0;
    [[nodiscard]] virtual bool canEnterTab(WorkflowTab tab) const noexcept = 0;
    [[nodiscard]] virtual bool selectTab(WorkflowTab tab) noexcept = 0;

    virtual void importSources(const std::vector<std::filesystem::path> &paths) = 0;
    [[nodiscard]] virtual bool dropSources(const std::vector<std::filesystem::path> &paths) = 0;
    virtual void clearSource() = 0;
    virtual void activateNextQueuedSource() = 0;

    virtual void removeRecentFile(const std::filesystem::path &path) = 0;
    virtual void markRecentFileAvailable(const std::filesystem::path &path, bool available) = 0;
    virtual void restoreRecentFiles(const std::vector<std::filesystem::path> &paths) = 0;

    [[nodiscard]] virtual const std::vector<std::filesystem::path> &queuedSources() const noexcept = 0;
    [[nodiscard]] virtual const std::vector<RecentFileEntry> &recentFiles() const noexcept = 0;
    [[nodiscard]] virtual const std::filesystem::path &activeSource() const noexcept = 0;
    [[nodiscard]] virtual bool hasBusyDropFeedback() const noexcept = 0;

    [[nodiscard]] virtual AnalysisRegion analysisRegion() const noexcept = 0;
    virtual void resetAnalysisRegion() noexcept = 0;
    [[nodiscard]] virtual bool setAnalysisRegion(const AnalysisRegion &region,
                                                 int sourceLengthSamples) noexcept = 0;
    [[nodiscard]] virtual bool setAnalysisRegionEnabled(bool enabled) noexcept = 0;

    [[nodiscard]] virtual FrameViewViewportState detectViewport() const noexcept = 0;
    virtual void setDetectViewport(const FrameViewViewportState &viewport) noexcept = 0;

};

}

#endif
