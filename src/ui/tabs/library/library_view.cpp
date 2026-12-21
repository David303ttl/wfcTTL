// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/library/library_view.h"

#include "ui/layout/layout_manager.h"
#include "ui/ui_constants.h"

namespace david303ttl::wfcTTL::ui::tabs {

namespace {
constexpr int kFrameViewHeight = core::constants::kUiLayoutFrameViewHeight;
constexpr int kSectionGap = core::constants::kUiLayoutSectionGap;
constexpr int kCompactButtonWidth = core::constants::kUiLayoutCompactButtonWidth;
constexpr int kLibrarySortModeLabelWidth = 110;
constexpr int kSideColumnDivisor = 4;
constexpr int kSideColumnMinWidth = 240;
constexpr int kSideColumnMaxWidth = 320;
constexpr int kPrimaryButtonHeight = 40;
}

LibraryView::LibraryView()
    : addCycleButton_("Add to chain"),
      removeCycleButton_("Delete"),
      moveUpButton_("Move Up"),
      moveDownButton_("Move Down"),
      swapEndsButton_("Swap Ends"),
      previewButton_("Preview"),
      librarySortButton_("Sort Library"),
      chainSortButton_("Sort"),
      saveCyclesButton_("Save detection"),
      sendToExportButton_("Send to Export"),
      undoButton_("Undo"),
      redoButton_("Redo"),
      saveMetadataButton_("Save Metadata"),
      bulkRenameButton_("Bulk Rename"),
      saveFilterPresetButton_("Save"),
      applyFilterPresetButton_("Apply"),
      deleteFilterPresetButton_("Delete")
{
    for (auto *component : std::initializer_list<juce::Component *>{&collections, &allSaved, &current, &filters,
            &renameCollection, &deleteCollection, &saveView, &collectionName, &resultMode, &similarity,
            &similarityCaption, &counts, &gridToggle, &selectAll, &grid})
        addAndMakeVisible(component);
    collections.setName("Collections");
    collections.setRowHeight(core::constants::kUiLayoutRowHeight);
    collectionName.setTextToShowWhenEmpty("Collection name", juce::Colours::grey);
    collectionName.setInputRestrictions(96);
    collectionName.setTooltip("Name a new collection or edit the name after clicking Rename.");
    renameCollection.setTooltip("Select a collection, click Rename, edit the name, then Enter or Apply. Escape cancels.");
    resultMode.addItem("All", 1);
    resultMode.addItem("Unique", 2);
    resultMode.addItem("Rejected", 3);
    resultMode.setSelectedId(1, juce::dontSendNotification);
    resultMode.setTooltip("Compare the combined search results across all checked collections.");
    similarityCaption.setText("Similarity limit", juce::dontSendNotification);
    similarity.setRange(0.0, 1.0, 0.01);
    similarity.setValue(core::constants::kDefaultSimilarityLimit, juce::dontSendNotification);
    similarity.setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 22);
    similarity.setScrollWheelEnabled(false);
    similarity.setTooltip("Lower limits retain fewer shapes. 1.00 keeps every cycle.");
    filters.setClickingTogglesState(true);
    filters.onClick = [this] {
        filters.setButtonText(filters.getToggleState() ? "Collections" : "Filters + metadata");
        resized();
    };
    gridToggle.setClickingTogglesState(true);
    gridToggle.onClick = [this] { resized(); };
    selectAll.setTooltip("Select every visible cycle (Ctrl+A).");
    selectAll.onClick = [this] { selectAllCycles(); };
    saveView.setTooltip("Copy every visible cycle into an independent named collection.");
    allSaved.setTooltip("Browse every saved collection. Click individual collections to combine them.");

    libraryCyclesListLabel_.setText("Cycles", juce::dontSendNotification);
    libraryChainListLabel_.setText("Export Chain (your selected order)", juce::dontSendNotification);
    targetFrameLabel_.setText("Target Count", juce::dontSendNotification);
    targetFrameLabel_.setTooltip("Shared cycle count for chain building (not export sample length).");
    targetFrameBox_.setTooltip("Shared cycle count for chain building (not export sample length).");

    searchEditor_.setTextToShowWhenEmpty("Search collections, sources, cycles, tags", juce::Colours::grey);
    searchEditor_.setTooltip("Filter library cycles.");
    tagFilterEditor_.setTextToShowWhenEmpty("Exact tag", juce::Colours::grey);
    f0FilterEditor_.setTextToShowWhenEmpty("F0 Hz min:max", juce::Colours::grey);
    centroidFilterEditor_.setTextToShowWhenEmpty("Centroid Hz min:max", juce::Colours::grey);
    rmsFilterEditor_.setTextToShowWhenEmpty("RMS min:max", juce::Colours::grey);
    for (auto *editor : {&f0FilterEditor_, &centroidFilterEditor_, &rmsFilterEditor_})
        editor->setTooltip("Inclusive range as min:max; either bound may be empty. Invalid ranges match no cycles.");
    tagFilterEditor_.setTooltip("Match an entire tag, ignoring ASCII letter case.");

    metadataLabel_.setText("Metadata", juce::dontSendNotification);
    displayNameEditor_.setTextToShowWhenEmpty("Display name", juce::Colours::grey);
    displayNameEditor_.setTooltip("User-facing name for selected library cycle.");
    tagsEditor_.setTextToShowWhenEmpty("Tags (comma separated)", juce::Colours::grey);
    tagsEditor_.setTooltip("Tags for selected library cycle.");
    saveMetadataButton_.setTooltip("Save the display name and tags of the selected library cycle.");
    bulkRenameButton_.setTooltip("Rename selected library cycles using the display name as a prefix and a sequence number; tags stay unchanged.");

    filterPresetLabel_.setText("Filter Presets", juce::dontSendNotification);
    presetNameEditor_.setTextToShowWhenEmpty("Preset name", juce::Colours::grey);
    presetNameEditor_.setTooltip("Name for saving current filter.");
    saveFilterPresetButton_.setTooltip("Save the current search as a preset.");
    applyFilterPresetButton_.setTooltip("Apply selected filter preset.");
    deleteFilterPresetButton_.setTooltip("Delete selected filter preset.");

    librarySortModeLabel_.setText("Sort by", juce::dontSendNotification);
    librarySortModeLabel_.setTooltip("Sort order of the library list.");

    addCycleButton_.setTooltip("Add selected cycles to the Export Chain; with nothing selected, adds the first visible cycle.");
    removeCycleButton_.setTooltip("Delete selected chain slots.");
    moveUpButton_.setTooltip("Move selected chain slot up.");
    moveDownButton_.setTooltip("Move selected chain slot down.");
    swapEndsButton_.setTooltip("Swap first and last chain slot.");
    librarySortModeBox_.setTooltip("Sort library cycles by cycle metrics or source name (natural sort asc/desc).");
    chainSortModeBox_.setTooltip("Chain sort mode.");
    librarySortButton_.setTooltip("Apply the sort order to the library list.");
    chainSortButton_.setTooltip("Sort the chain.");
    saveCyclesButton_.setTooltip("Save all Detect results. Enter a collection name to save a new copy.");
    sendToExportButton_.setTooltip("Switch to Export tab with current chain.");
    undoButton_.setTooltip("Undo chain edit.");
    redoButton_.setTooltip("Redo chain edit.");

    for (int option : core::constants::kDigitaktFrameCountOptions)
    {
        targetFrameBox_.addItem(juce::String(option), option);
    }

    for (auto *component : {
             static_cast<juce::Component *>(&statusLabel_),
             static_cast<juce::Component *>(&addCycleButton_),
             static_cast<juce::Component *>(&removeCycleButton_),
             static_cast<juce::Component *>(&moveUpButton_),
             static_cast<juce::Component *>(&moveDownButton_),
             static_cast<juce::Component *>(&swapEndsButton_),
             static_cast<juce::Component *>(&previewButton_),
             static_cast<juce::Component *>(&librarySortModeLabel_),
             static_cast<juce::Component *>(&librarySortModeBox_),
             static_cast<juce::Component *>(&librarySortButton_),
             static_cast<juce::Component *>(&chainSortModeBox_),
             static_cast<juce::Component *>(&chainSortButton_),
             static_cast<juce::Component *>(&saveCyclesButton_),
             static_cast<juce::Component *>(&sendToExportButton_),
             static_cast<juce::Component *>(&undoButton_),
             static_cast<juce::Component *>(&redoButton_),
             static_cast<juce::Component *>(&libraryCyclesListLabel_),
             static_cast<juce::Component *>(&libraryChainListLabel_),
             static_cast<juce::Component *>(&targetFrameLabel_),
             static_cast<juce::Component *>(&targetFrameBox_),
             static_cast<juce::Component *>(&searchEditor_),
             static_cast<juce::Component *>(&tagFilterEditor_),
             static_cast<juce::Component *>(&f0FilterEditor_),
             static_cast<juce::Component *>(&centroidFilterEditor_),
             static_cast<juce::Component *>(&rmsFilterEditor_),
             static_cast<juce::Component *>(&metadataLabel_),
             static_cast<juce::Component *>(&displayNameEditor_),
             static_cast<juce::Component *>(&tagsEditor_),
             static_cast<juce::Component *>(&saveMetadataButton_),
             static_cast<juce::Component *>(&bulkRenameButton_),
             static_cast<juce::Component *>(&filterPresetLabel_),
             static_cast<juce::Component *>(&filterPresetBox_),
             static_cast<juce::Component *>(&presetNameEditor_),
             static_cast<juce::Component *>(&saveFilterPresetButton_),
             static_cast<juce::Component *>(&applyFilterPresetButton_),
             static_cast<juce::Component *>(&deleteFilterPresetButton_),
             static_cast<juce::Component *>(&libraryCyclesList_),
             static_cast<juce::Component *>(&chainList_),
             static_cast<juce::Component *>(&libraryFrameView_),
             })
    {
        addAndMakeVisible(*component);
    }
}

void LibraryView::resized()
{
    const auto row = core::constants::kUiLayoutRowHeight;
    const auto gap = core::constants::kUiLayoutGap;
    auto bounds = getLocalBounds();
    const auto take = [row, gap](juce::Rectangle<int> &area) {
        auto line = area.removeFromTop(row);
        area.removeFromTop(gap);
        return line;
    };
    const auto sideWidth = std::clamp(bounds.getWidth() / kSideColumnDivisor, kSideColumnMinWidth, kSideColumnMaxWidth);

    statusLabel_.setBounds(bounds.removeFromBottom(row));
    bounds.removeFromBottom(gap);
    auto sidebar = bounds.removeFromLeft(sideWidth);
    bounds.removeFromLeft(kSectionGap);
    filters.setBounds(take(sidebar));
    searchEditor_.setBounds(take(sidebar));
    const auto advanced = filters.getToggleState();
    for (auto *control : std::initializer_list<juce::Component *>{&tagFilterEditor_, &f0FilterEditor_, &centroidFilterEditor_,
            &rmsFilterEditor_, &filterPresetLabel_, &filterPresetBox_, &presetNameEditor_, &saveFilterPresetButton_,
            &applyFilterPresetButton_, &deleteFilterPresetButton_, &metadataLabel_, &displayNameEditor_, &tagsEditor_,
            &saveMetadataButton_, &bulkRenameButton_})
        control->setVisible(advanced);
    for (auto *control : std::initializer_list<juce::Component *>{&allSaved, &current, &collections, &collectionName,
            &renameCollection, &deleteCollection, &saveView, &saveCyclesButton_})
        control->setVisible(!advanced);
    if (advanced)
    {
        for (auto *editor : {&tagFilterEditor_, &f0FilterEditor_, &centroidFilterEditor_, &rmsFilterEditor_})
            editor->setBounds(take(sidebar));
        filterPresetLabel_.setBounds(take(sidebar));
        filterPresetBox_.setBounds(take(sidebar));
        presetNameEditor_.setBounds(take(sidebar));
        layout::LayoutManager::layoutEqualRow(take(sidebar),
            {&saveFilterPresetButton_, &applyFilterPresetButton_, &deleteFilterPresetButton_}, kSectionGap);
        metadataLabel_.setBounds(take(sidebar));
        displayNameEditor_.setBounds(take(sidebar));
        tagsEditor_.setBounds(take(sidebar));
        layout::LayoutManager::layoutEqualRow(take(sidebar), {&saveMetadataButton_, &bulkRenameButton_}, kSectionGap);
    }
    else
    {
        layout::LayoutManager::layoutEqualRow(take(sidebar), {&allSaved, &current}, kSectionGap);
        layout::LayoutManager::layoutEqualRow(sidebar.removeFromBottom(row),
                                               {&renameCollection, &deleteCollection}, kSectionGap);
        sidebar.removeFromBottom(gap);
        layout::LayoutManager::layoutEqualRow(sidebar.removeFromBottom(row),
                                               {&saveCyclesButton_, &saveView}, kSectionGap);
        sidebar.removeFromBottom(gap);
        collectionName.setBounds(sidebar.removeFromBottom(row));
        sidebar.removeFromBottom(gap);
        collections.setBounds(sidebar);
    }

    auto chain = bounds.removeFromRight(sideWidth);
    bounds.removeFromRight(kSectionGap);
    libraryChainListLabel_.setBounds(take(chain));
    auto targetRow = take(chain);
    targetFrameLabel_.setBounds(targetRow.removeFromLeft(targetRow.getWidth() / 2));
    targetFrameBox_.setBounds(targetRow);
    sendToExportButton_.setBounds(chain.removeFromBottom(kPrimaryButtonHeight));
    chain.removeFromBottom(kSectionGap);
    const auto takeBottom = [row, gap](juce::Rectangle<int> &area) {
        auto line = area.removeFromBottom(row);
        area.removeFromBottom(gap);
        return line;
    };
    layout::LayoutManager::layoutEqualRow(takeBottom(chain), {&undoButton_, &redoButton_}, kSectionGap);
    auto chainSortRow = takeBottom(chain);
    chainSortButton_.setBounds(chainSortRow.removeFromRight(std::min(kCompactButtonWidth, chainSortRow.getWidth())));
    chainSortRow.removeFromRight(kSectionGap);
    chainSortModeBox_.setBounds(chainSortRow);
    layout::LayoutManager::layoutEqualRow(takeBottom(chain), {&swapEndsButton_, &removeCycleButton_}, kSectionGap);
    layout::LayoutManager::layoutEqualRow(takeBottom(chain), {&moveUpButton_, &moveDownButton_}, kSectionGap);
    chainList_.setBounds(chain);

    auto mode = take(bounds);
    gridToggle.setBounds(mode.removeFromRight(54));
    mode.removeFromRight(gap);
    resultMode.setBounds(mode.removeFromLeft(100));
    similarityCaption.setBounds(mode.removeFromLeft(110));
    similarity.setBounds(mode);
    counts.setBounds(take(bounds));
    auto headerRow = take(bounds);
    librarySortButton_.setBounds(headerRow.removeFromRight(std::min(kCompactButtonWidth, headerRow.getWidth())));
    headerRow.removeFromRight(kSectionGap);
    librarySortModeBox_.setBounds(
        headerRow.removeFromRight(std::min(core::constants::kUiDropdownSortWidth, headerRow.getWidth())));
    headerRow.removeFromRight(kSectionGap);
    librarySortModeLabel_.setBounds(
        headerRow.removeFromRight(std::min(kLibrarySortModeLabelWidth, headerRow.getWidth())));
    selectAll.setBounds(headerRow.removeFromRight(std::min(kCompactButtonWidth, headerRow.getWidth() / 2)));
    headerRow.removeFromRight(kSectionGap);
    libraryCyclesListLabel_.setBounds(headerRow);
    layout::LayoutManager::layoutEqualRow(bounds.removeFromBottom(row),
                                          {&addCycleButton_, &previewButton_}, kSectionGap);
    bounds.removeFromBottom(gap);
    libraryFrameView_.setBounds(bounds.removeFromBottom(std::min(kFrameViewHeight, bounds.getHeight() / 2)));
    bounds.removeFromBottom(gap);
    const auto list = gridToggle.getToggleState();
    gridToggle.setButtonText(list ? "Grid" : "List");
    libraryCyclesList_.setVisible(list);
    grid.setVisible(!list);
    grid.setBounds(bounds);
    libraryCyclesList_.setBounds(bounds);
}

void LibraryView::selectAllCycles()
{
    const auto rows = libraryCyclesList_.getListBoxModel() != nullptr
                          ? libraryCyclesList_.getListBoxModel()->getNumRows()
                          : 0;
    if (rows > 0)
        libraryCyclesList_.selectRangeOfRows(0, rows - 1, true);
}

juce::Label &LibraryView::statusLabel() noexcept { return statusLabel_; }
juce::TextButton &LibraryView::addCycleButton() noexcept { return addCycleButton_; }
juce::TextButton &LibraryView::removeCycleButton() noexcept { return removeCycleButton_; }
juce::TextButton &LibraryView::moveUpButton() noexcept { return moveUpButton_; }
juce::TextButton &LibraryView::moveDownButton() noexcept { return moveDownButton_; }
juce::TextButton &LibraryView::swapEndsButton() noexcept { return swapEndsButton_; }
juce::TextButton &LibraryView::previewButton() noexcept { return previewButton_; }
juce::Label &LibraryView::librarySortModeLabel() noexcept { return librarySortModeLabel_; }
juce::ComboBox &LibraryView::librarySortModeBox() noexcept { return librarySortModeBox_; }
juce::TextButton &LibraryView::librarySortButton() noexcept { return librarySortButton_; }
juce::ComboBox &LibraryView::chainSortModeBox() noexcept { return chainSortModeBox_; }
juce::TextButton &LibraryView::chainSortButton() noexcept { return chainSortButton_; }
juce::TextButton &LibraryView::saveCyclesButton() noexcept { return saveCyclesButton_; }
juce::TextButton &LibraryView::sendToExportButton() noexcept { return sendToExportButton_; }
juce::TextButton &LibraryView::undoButton() noexcept { return undoButton_; }
juce::TextButton &LibraryView::redoButton() noexcept { return redoButton_; }
juce::Label &LibraryView::libraryCyclesListLabel() noexcept { return libraryCyclesListLabel_; }
juce::Label &LibraryView::libraryChainListLabel() noexcept { return libraryChainListLabel_; }
juce::Label &LibraryView::targetFrameLabel() noexcept { return targetFrameLabel_; }
juce::ComboBox &LibraryView::targetFrameBox() noexcept { return targetFrameBox_; }
juce::TextEditor &LibraryView::searchEditor() noexcept { return searchEditor_; }
juce::TextEditor &LibraryView::tagFilterEditor() noexcept { return tagFilterEditor_; }
juce::TextEditor &LibraryView::f0FilterEditor() noexcept { return f0FilterEditor_; }
juce::TextEditor &LibraryView::centroidFilterEditor() noexcept { return centroidFilterEditor_; }
juce::TextEditor &LibraryView::rmsFilterEditor() noexcept { return rmsFilterEditor_; }
juce::Label &LibraryView::metadataLabel() noexcept { return metadataLabel_; }
juce::TextEditor &LibraryView::displayNameEditor() noexcept { return displayNameEditor_; }
juce::TextEditor &LibraryView::tagsEditor() noexcept { return tagsEditor_; }
juce::TextButton &LibraryView::saveMetadataButton() noexcept { return saveMetadataButton_; }
juce::TextButton &LibraryView::bulkRenameButton() noexcept { return bulkRenameButton_; }
juce::Label &LibraryView::filterPresetLabel() noexcept { return filterPresetLabel_; }
juce::ComboBox &LibraryView::filterPresetBox() noexcept { return filterPresetBox_; }
juce::TextEditor &LibraryView::presetNameEditor() noexcept { return presetNameEditor_; }
juce::TextButton &LibraryView::saveFilterPresetButton() noexcept { return saveFilterPresetButton_; }
juce::TextButton &LibraryView::applyFilterPresetButton() noexcept { return applyFilterPresetButton_; }
juce::TextButton &LibraryView::deleteFilterPresetButton() noexcept { return deleteFilterPresetButton_; }
juce::ListBox &LibraryView::libraryCyclesList() noexcept { return libraryCyclesList_; }
juce::ListBox &LibraryView::chainList() noexcept { return chainList_; }
FrameViewComponent &LibraryView::frameView() noexcept { return libraryFrameView_; }

}
