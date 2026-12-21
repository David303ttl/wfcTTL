// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_CONTROLLER_H
#define DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_CONTROLLER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/frame_view.h"
#include "ui/workflow_ports/workflow_import_port.h"
#include "ui/workflow_ports/workflow_persistence_port.h"

namespace david303ttl::wfcTTL::ui::import {

class ImportModel;
class ImportView;

class ImportController
{
public:
    ImportController(ImportModel &model, ImportView &view,
                     david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort,
                     david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort);
    ~ImportController() = default;

    void initialize();

    void restorePresetLock();

private:
    void handleSourceButtonClicked();
    void handleQueuedSourceActivated();
    void handleClearClicked();
    void handleDeleteRecentClicked();
    void handleUseRegionToggled(bool useRegion);
    void handlePresetRangeLockToggled(bool enabled);
    void handleResetRegionClicked();
    void handleRegionSelectionChanged(const RegionSelection &region);
    void handleRegionPreset(int seconds);
    void handleGoToRegionStart();
    void handleGoToRegionEnd();
    void handleFitFullFile();
    void handleFitRegion();

    void applyPresetRangeLockToView();

    ImportModel &model_;
    ImportView &view_;
    david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort_;
    david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort_;

    std::unique_ptr<juce::FileChooser> importChooser_;
    bool presetRangeLockEnabled_{true};
    int lockedPresetDurationSeconds_{0};

    std::function<void(const RegionSelection &)> regionSelectionCallback_;
};

}

#endif
