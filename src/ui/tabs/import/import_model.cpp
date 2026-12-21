// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/import/import_model.h"

#include "ui/workflow_aux_state_manager.h"

namespace david303ttl::wfcTTL::ui::import {

ImportModel::ImportModel(david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort) : importPort_(importPort)
{
}

std::pair<int64_t, int64_t> ImportModel::region() const
{
    const auto region = importPort_.analysisRegion();
    return {region.startSample, region.endSample};
}

void ImportModel::removeRecentFileByIndex(int index)
{
    const auto &recent = importPort_.recentFiles();
    if (index >= 0 && static_cast<size_t>(index) < recent.size())
    {
        importPort_.removeRecentFile(recent[static_cast<size_t>(index)].path);
        if (onRecentFilesChanged)
            onRecentFilesChanged();
    }
}

void ImportModel::activateNextQueuedSource()
{
    importPort_.activateNextQueuedSource();
    if (onSourceChanged)
        onSourceChanged();
}

void ImportModel::clearSource()
{
    importPort_.clearSource();
    if (onSourceChanged)
        onSourceChanged();
}

void ImportModel::importSources(const std::vector<std::filesystem::path> &paths)
{
    importPort_.importSources(paths);
    if (onSourceChanged)
        onSourceChanged();
}

void ImportModel::dropSources(const std::vector<std::filesystem::path> &paths)
{
    if (!importPort_.dropSources(paths))
    {
        if (onQueuedFilesChanged)
            onQueuedFilesChanged();
        return;
    }
    if (onSourceChanged)
        onSourceChanged();
}

void ImportModel::resetAnalysisRegion()
{
    importPort_.resetAnalysisRegion();
    if (onRegionChanged)
        onRegionChanged();
}

void ImportModel::setAnalysisRegionEnabled(bool enabled)
{
    static_cast<void>(importPort_.setAnalysisRegionEnabled(enabled));
    if (onRegionChanged)
        onRegionChanged();
}

bool ImportModel::setAnalysisRegion(int64_t start, int64_t end, int sourceLengthSamples)
{
    if (start < 0)
    {
        start = 0;
    }
    
    if (sourceLengthSamples > 0 && end > sourceLengthSamples)
    {
        end = sourceLengthSamples;
    }
    
    if (start >= end)
    {
        return false;
    }
    
    AnalysisRegion region;
    region.startSample = static_cast<int>(start);
    region.endSample = static_cast<int>(end);
    region.enabled = true;
    
    const bool result = importPort_.setAnalysisRegion(region, sourceLengthSamples);
    if (result && onRegionChanged)
    {
        onRegionChanged();
    }
    
    return result;
}

}
