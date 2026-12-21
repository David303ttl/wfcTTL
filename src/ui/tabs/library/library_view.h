// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_VIEW_H
#define DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_VIEW_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/frame_view.h"
#include "ui/tabs/detect/cycle_grid.h"

namespace david303ttl::wfcTTL::ui::tabs {

class LibraryView : public juce::Component
{
public:
    LibraryView();

    ~LibraryView() = default;

    void resized() override;

    [[nodiscard]] juce::Label &statusLabel() noexcept;
    [[nodiscard]] juce::TextButton &addCycleButton() noexcept;
    [[nodiscard]] juce::TextButton &removeCycleButton() noexcept;
    [[nodiscard]] juce::TextButton &moveUpButton() noexcept;
    [[nodiscard]] juce::TextButton &moveDownButton() noexcept;
    [[nodiscard]] juce::TextButton &swapEndsButton() noexcept;
    [[nodiscard]] juce::TextButton &previewButton() noexcept;
    [[nodiscard]] juce::Label &librarySortModeLabel() noexcept;
    [[nodiscard]] juce::ComboBox &librarySortModeBox() noexcept;
    [[nodiscard]] juce::TextButton &librarySortButton() noexcept;
    [[nodiscard]] juce::ComboBox &chainSortModeBox() noexcept;
    [[nodiscard]] juce::TextButton &chainSortButton() noexcept;
    [[nodiscard]] juce::TextButton &saveCyclesButton() noexcept;
    [[nodiscard]] juce::TextButton &sendToExportButton() noexcept;
    [[nodiscard]] juce::TextButton &undoButton() noexcept;
    [[nodiscard]] juce::TextButton &redoButton() noexcept;
    [[nodiscard]] juce::Label &libraryCyclesListLabel() noexcept;
    [[nodiscard]] juce::Label &libraryChainListLabel() noexcept;
    [[nodiscard]] juce::Label &targetFrameLabel() noexcept;
    [[nodiscard]] juce::ComboBox &targetFrameBox() noexcept;
    [[nodiscard]] juce::TextEditor &searchEditor() noexcept;
    [[nodiscard]] juce::TextEditor &tagFilterEditor() noexcept;
    [[nodiscard]] juce::TextEditor &f0FilterEditor() noexcept;
    [[nodiscard]] juce::TextEditor &centroidFilterEditor() noexcept;
    [[nodiscard]] juce::TextEditor &rmsFilterEditor() noexcept;
    [[nodiscard]] juce::Label &metadataLabel() noexcept;
    [[nodiscard]] juce::TextEditor &displayNameEditor() noexcept;
    [[nodiscard]] juce::TextEditor &tagsEditor() noexcept;
    [[nodiscard]] juce::TextButton &saveMetadataButton() noexcept;
    [[nodiscard]] juce::TextButton &bulkRenameButton() noexcept;
    [[nodiscard]] juce::Label &filterPresetLabel() noexcept;
    [[nodiscard]] juce::ComboBox &filterPresetBox() noexcept;
    [[nodiscard]] juce::TextEditor &presetNameEditor() noexcept;
    [[nodiscard]] juce::TextButton &saveFilterPresetButton() noexcept;
    [[nodiscard]] juce::TextButton &applyFilterPresetButton() noexcept;
    [[nodiscard]] juce::TextButton &deleteFilterPresetButton() noexcept;
    [[nodiscard]] juce::ListBox &libraryCyclesList() noexcept;
    [[nodiscard]] juce::ListBox &chainList() noexcept;
    [[nodiscard]] FrameViewComponent &frameView() noexcept;

    juce::ListBox collections;
    juce::TextButton allSaved{"All saved"}, current{"Current detection"}, filters{"Filters + metadata"};
    juce::TextButton renameCollection{"Rename"}, deleteCollection{"Delete"}, saveView{"Save view"};
    juce::TextEditor collectionName;
    juce::ComboBox resultMode;
    juce::Slider similarity;
    juce::Label similarityCaption, counts;
    juce::TextButton gridToggle{"List"};
    juce::TextButton selectAll{"Select All"};
    void selectAllCycles();
    detect::CycleGrid grid;

private:
    juce::Label statusLabel_;
    juce::TextButton addCycleButton_;
    juce::TextButton removeCycleButton_;
    juce::TextButton moveUpButton_;
    juce::TextButton moveDownButton_;
    juce::TextButton swapEndsButton_;
    juce::TextButton previewButton_;
    juce::Label librarySortModeLabel_;
    juce::ComboBox librarySortModeBox_;
    juce::TextButton librarySortButton_;
    juce::ComboBox chainSortModeBox_;
    juce::TextButton chainSortButton_;
    juce::TextButton saveCyclesButton_;
    juce::TextButton sendToExportButton_;
    juce::TextButton undoButton_;
    juce::TextButton redoButton_;
    juce::Label libraryCyclesListLabel_;
    juce::Label libraryChainListLabel_;
    juce::Label targetFrameLabel_;
    juce::ComboBox targetFrameBox_;
    juce::TextEditor searchEditor_;
    juce::TextEditor tagFilterEditor_;
    juce::TextEditor f0FilterEditor_;
    juce::TextEditor centroidFilterEditor_;
    juce::TextEditor rmsFilterEditor_;
    juce::Label metadataLabel_;
    juce::TextEditor displayNameEditor_;
    juce::TextEditor tagsEditor_;
    juce::TextButton saveMetadataButton_;
    juce::TextButton bulkRenameButton_;
    juce::Label filterPresetLabel_;
    juce::ComboBox filterPresetBox_;
    juce::TextEditor presetNameEditor_;
    juce::TextButton saveFilterPresetButton_;
    juce::TextButton applyFilterPresetButton_;
    juce::TextButton deleteFilterPresetButton_;
    juce::ListBox libraryCyclesList_;
    juce::ListBox chainList_;
    FrameViewComponent libraryFrameView_;
};

}

#endif
