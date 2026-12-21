// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_CONTROLLER_H
#define DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_CONTROLLER_H

#include "ui/workflow_ports/workflow_export_port.h"
#include "ui/workflow_ports/workflow_runtime_port.h"
#include "ui/workflow_ports/workflow_persistence_port.h"

namespace david303ttl::wfcTTL::ui {
struct MainPanel;
}

namespace david303ttl::wfcTTL::ui::tabs {

class ExportModel;
class ExportView;

class ExportController {
public:
    ExportController(ExportModel &model, ExportView &view,
                     david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                     david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                     david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort,
                     david303ttl::wfcTTL::ui::MainPanel &panel);

    void initialize();
    void refreshView();

private:
    void handleSampleRateChanged();
    void handleFrameLengthChanged();
    void handleResamplerPolicyChanged();
    void handleDitherModeChanged();
    void handleNumBinsChanged();
    void handleTargetLengthCyclesToggled();
    void handleResetExport();
    void handleRunExport();
    void handleCancel();
    void handleDismissCrashNotice();
    void handleOpenExportDirectory();
    void handleSelectBasicTier();
    void handleSelectAdvancedTier();

    ExportModel &model_;
    ExportView &view_;
    david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort_;
    david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort_;
    david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort_;
    david303ttl::wfcTTL::ui::MainPanel &panel_;
};

}

#endif
