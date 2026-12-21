// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export_controller.h"

#include "core/constants.h"
#include "ui/helpers/folder_reveal.h"
#include "ui/helpers/path_helpers.h"
#include "ui/main-panel.h"
#include "ui/main-panel_ui_ids.h"
#include "ui/settings_text_codec.h"
#include "ui/tabs/export/export_model.h"
#include "ui/tabs/export/export_view.h"

namespace david303ttl::wfcTTL::ui::tabs {

namespace {
constexpr char kMissingExportDirDialogTitle[] = "Export Folder Not Found";
constexpr char kMissingExportDirDialogPrefix[] = "The last export directory no longer exists:\n";

}

ExportController::ExportController(ExportModel &model, ExportView &view,
                                   david303ttl::wfcTTL::ui::IWorkflowExportPort &exportPort,
                                   david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                                   david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort,
                                   david303ttl::wfcTTL::ui::MainPanel &panel)
    : model_(model), view_(view), exportPort_(exportPort), runtimePort_(runtimePort),
      persistencePort_(persistencePort), panel_(panel)
{
}

void ExportController::initialize()
{
    view_.sampleRateBox().onChange = [this]() { handleSampleRateChanged(); };
    view_.frameLengthBox().onChange = [this]() { handleFrameLengthChanged(); };
    view_.resamplerPolicyBox().onChange = [this]() { handleResamplerPolicyChanged(); };
    view_.ditherModeBox().onChange = [this]() { handleDitherModeChanged(); };
    view_.numBinsBox().onChange = [this]() { handleNumBinsChanged(); };
    view_.resetExportButton().onClick = [this]() { handleResetExport(); };
    view_.exportButton().onClick = [this]() { handleRunExport(); };
    view_.previewButton().onClick = [this]() {
        if (runtimePort_.preview().active)
        {
            panel_.stopPreviewPlayback();
            runtimePort_.stopPreview();
        }
        else
        {
            panel_.selectFocusedCycleFromChainRow(panel_.selectedChainIndex());
            if (panel_.startPreviewPlayback())
                static_cast<void>(runtimePort_.startPreview());
        }
        panel_.refreshView();
    };
    view_.cancelButton().onClick = [this]() { handleCancel(); };
    view_.dismissCrashNoticeButton().onClick = [this]() { handleDismissCrashNotice(); };
    view_.detailsToggle().onClick = [this]() {
        view_.detailsToggle().setButtonText(view_.detailsToggle().getToggleState() ? "Hide details" : "Show details");
        view_.resized();
        panel_.refreshView();
    };
    view_.chainSelector().onChange = [this]() { panel_.refreshView(); };
    view_.openExportDirButton().onClick = [this]() { handleOpenExportDirectory(); };
    view_.targetLengthCyclesToggle().onClick = [this]() { handleTargetLengthCyclesToggled(); };
    view_.cycleFilenameTemplateEditor().onTextChange = [this]() {
        auto settings = exportPort_.exportSettings();
        settings.cycleFilenameTemplate = view_.cycleFilenameTemplateEditor().getText().toStdString();
        static_cast<void>(exportPort_.setExportSettings(settings));
    };
    view_.cycleFilenameTemplateEditor().onFocusLost = [this]() { panel_.persistUserSettings(); };
    view_.tierBasicButton().onClick = [this]() { handleSelectBasicTier(); };
    view_.tierAdvancedButton().onClick = [this]() { handleSelectAdvancedTier(); };

    refreshView();
}

void ExportController::refreshView()
{
    model_.setHasExportDirectory(!panel_.lastSuccessfulExportDirData().empty());
    view_.targetLengthCyclesToggle().setToggleState(exportPort_.exportSettings().targetLengthCycles,
                                                    juce::dontSendNotification);
    if (!view_.cycleFilenameTemplateEditor().hasKeyboardFocus(true))
        view_.cycleFilenameTemplateEditor().setText(exportPort_.exportSettings().cycleFilenameTemplate,
                                                    juce::dontSendNotification);
}

void ExportController::handleTargetLengthCyclesToggled()
{
    auto settings = exportPort_.exportSettings();
    settings.targetLengthCycles = view_.targetLengthCyclesToggle().getToggleState();
    static_cast<void>(exportPort_.setExportSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleSampleRateChanged()
{
    auto settings = exportPort_.exportSettings();
    settings.setSampleRate(view_.sampleRateBox().getSelectedId());
    static_cast<void>(exportPort_.setExportSettings(settings));
    panel_.refreshFocusedPreview();
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleFrameLengthChanged()
{
    auto settings = exportPort_.exportSettings();
    settings.frameLength = view_.frameLengthBox().getSelectedId();
    static_cast<void>(exportPort_.setExportSettings(settings));
    panel_.refreshFocusedPreview();
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleResamplerPolicyChanged()
{
    auto settings = exportPort_.exportSettings();
    settings.resamplerPolicy = panel_ids::resamplerPolicyFromItemId(view_.resamplerPolicyBox().getSelectedId());
    static_cast<void>(exportPort_.setExportSettings(settings));
    panel_.refreshFocusedPreview();
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleDitherModeChanged()
{
    auto settings = exportPort_.exportSettings();
    settings.ditherMode = panel_ids::ditherModeFromItemId(view_.ditherModeBox().getSelectedId());
    static_cast<void>(exportPort_.setExportSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleNumBinsChanged()
{
    auto settings = exportPort_.selectionSettings();
    settings.numBins = view_.numBinsBox().getSelectedId();
    static_cast<void>(exportPort_.setSelectionSettings(settings));
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleResetExport()
{
    static_cast<void>(exportPort_.setExportSettings(david303ttl::wfcTTL::ui::ExportSettings::defaults()));
    panel_.refreshFocusedPreview();
    panel_.persistUserSettings();
    panel_.refreshView();
}

void ExportController::handleRunExport()
{
    panel_.runExportOperation();
}

void ExportController::handleCancel()
{
    runtimePort_.requestCancel();
    panel_.requestWorkerCancel();
    panel_.refreshView();
}

void ExportController::handleDismissCrashNotice()
{
    if (!persistencePort_.crashNotice())
    {
        return;
    }
    persistencePort_.dismissCrashNotice(persistencePort_.crashNotice()->crashId);
    panel_.refreshView();
}

void ExportController::handleOpenExportDirectory()
{
    if (!model_.hasExportDirectory())
    {
        return;
    }
    helpers::revealFolderOrExplain(panel_.lastSuccessfulExportDirData(), kMissingExportDirDialogTitle,
                          kMissingExportDirDialogPrefix);
}

void ExportController::handleSelectBasicTier()
{
    exportPort_.setCurrentTier(ProductTab::ChainExport, SettingsTier::Basic);
    panel_.persistUserSettings();
    panel_.refreshView();
    view_.resized();
}

void ExportController::handleSelectAdvancedTier()
{
    exportPort_.setCurrentTier(ProductTab::ChainExport, SettingsTier::Advanced);
    panel_.persistUserSettings();
    panel_.refreshView();
    view_.resized();
}

}
