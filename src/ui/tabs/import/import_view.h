// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_VIEW_H
#define DAVID303TTL_WFCTTL_UI_TABS_IMPORT_IMPORT_VIEW_H

#include <functional>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/constants.h"
#include "ui/frame_view.h"

namespace david303ttl::wfcTTL::ui::import {

class ImportView : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    ImportView();
    ~ImportView() override = default;

    std::function<void()> onSourceButtonClicked;
    std::function<void(const juce::StringArray &)> onFilesDropped;
    std::function<void()> onQueuedSourceActivated;
    std::function<void()> onClearClicked;
    std::function<void()> onDeleteRecentClicked;
    std::function<void(bool)> onUseRegionToggled;
    std::function<void(bool)> onPresetRangeLockToggled;
    std::function<void()> onResetRegionClicked;
    std::function<void()> onRegion15sClicked;
    std::function<void()> onRegion30sClicked;
    std::function<void()> onRegion60sClicked;
    std::function<void()> onGoToRegionStartClicked;
    std::function<void()> onGoToRegionEndClicked;
    std::function<void()> onFitFullFileClicked;
    std::function<void()> onFitRegionClicked;

    void setSourceInfo(const std::string &info);
    void setRegionInfo(const std::string &info);
    void setStatus(const std::string &status);
    void setRecentFilesModel(juce::ListBoxModel *model);
    void setQueuedFilesModel(juce::ListBoxModel *model);
    void setUseRegionToggleState(bool enabled);
    void setPresetRangeLockToggleState(bool enabled);

    FrameViewComponent &importFrameView() { return importFrameView_; }
    juce::ListBox &recentFilesList() { return recentFilesList_; }
    juce::ListBox &queuedFilesList() { return queuedFilesList_; }

    int getSelectedRecentIndex() const { return recentFilesList_.getSelectedRow(); }
    void setSelectedRecentIndex(int index) { recentFilesList_.selectRow(index); }
    void refreshFileLists();
    void triggerImportSourceClick();
    void setImportActionsEnabled(bool canImport, bool canActivateQueue, bool canClear, bool canDeleteRecent,
                                 bool canToggleRegion, bool canResetRegion);

    void resized() override;
    void paint(juce::Graphics &g) override;
    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;

private:
    juce::TextButton importSourceButton_{"Import Sources..."};
    juce::TextButton loadQueuedSourceButton_{"Activate Queue Head"};
    juce::TextButton clearImportButton_{"Clear Source"};
    juce::TextButton deleteRecentButton_{"Delete Recent"};
    juce::ToggleButton importUseRegionToggle_{"Enable Analysis Region"};
    juce::ToggleButton presetRangeLockToggle_{"Lock Preset Length"};
    juce::TextButton importResetRegionButton_{"Reset To Full"};
    juce::TextButton region15sButton_{"15s"};
    juce::TextButton region30sButton_{"30s"};
    juce::TextButton region60sButton_{"60s"};
    juce::TextButton goToStartButton_{"Go to Start"};
    juce::TextButton goToEndButton_{"Go to End"};
    juce::TextButton fitFullFileButton_{"Fit File"};
    juce::TextButton fitRegionButton_{"Fit Region"};
    juce::Label importActiveSourceInfo_;
    juce::Label importRegionInfo_;
    juce::Label importRecentListLabel_;
    juce::Label importQueueListLabel_;
    juce::ListBox recentFilesList_;
    juce::ListBox queuedFilesList_;
    FrameViewComponent importFrameView_;
    juce::Label importStatus_;

    static constexpr int kImportRegionToggleWidth = 180;
    static constexpr int kPresetRangeLockWidth = 160;
    static constexpr int kImportRegionResetWidth = 130;
    static constexpr int kPresetButtonWidth = 42;
    static constexpr int kNavButtonWidth = 70;
    static constexpr int kFitFullFileButtonWidth = 60;
    static constexpr int kFitRegionButtonWidth = 74;
    static constexpr int kSidebarWidthDivisor = 4;
    static constexpr int kSidebarMinWidth = 240;
    static constexpr int kSidebarMaxWidth = 340;
    static constexpr int kPrimaryButtonHeight = 40;
    static constexpr int kSidebarFixedRows = 4;
    static constexpr int kRecentListShare = 3;
    static constexpr int kListShareTotal = 5;
    static constexpr int kSectionGap = core::constants::kUiLayoutSectionGap;

    void setupWidgets();
    void wireInternalSignals();
};

}

#endif
