// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_MODEL_H
#define DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_MODEL_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <utility>
#include <vector>

#include "ui/workflow_aux_state_manager.h"
#include "ui/workflow_ports/workflow_import_port.h"

namespace david303ttl::wfcTTL::ui::import {

class ImportModel
{
public:
    explicit ImportModel(david303ttl::wfcTTL::ui::IWorkflowImportPort &workflow);

    [[nodiscard]] std::pair<int64_t, int64_t> region() const;

    void removeRecentFileByIndex(int index);

    void activateNextQueuedSource();

    void clearSource();

    void importSources(const std::vector<std::filesystem::path> &paths);
    void dropSources(const std::vector<std::filesystem::path> &paths);

    void resetAnalysisRegion();
    void setAnalysisRegionEnabled(bool enabled);

    bool setAnalysisRegion(int64_t start, int64_t end, int sourceLengthSamples);

    std::function<void()> onSourceChanged;
    std::function<void()> onRecentFilesChanged;
    std::function<void()> onQueuedFilesChanged;
    std::function<void()> onRegionChanged;

private:
    david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort_;
};

}

#endif
