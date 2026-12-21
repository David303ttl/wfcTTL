// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/import/import_view.h"

#include <algorithm>

#include "core/constants.h"
#include "ui/ui_constants.h"

namespace david303ttl::wfcTTL::ui::import {

bool ImportView::isInterestedInFileDrag(const juce::StringArray &files)
{
    return !files.isEmpty() && importSourceButton_.isEnabled();
}

void ImportView::filesDropped(const juce::StringArray &files, int, int)
{
    if (isInterestedInFileDrag(files) && onFilesDropped)
    {
        onFilesDropped(files);
    }
}

namespace {

void showToggleState(juce::ToggleButton &toggle, const bool on)
{
    const auto wasEnabled = toggle.isEnabled();
    toggle.setEnabled(true);
    toggle.setToggleState(on, juce::dontSendNotification);
    toggle.setEnabled(wasEnabled);
}

}

ImportView::ImportView()
{
    setupWidgets();
    wireInternalSignals();
}

void ImportView::setupWidgets()
{
    auto setupLabel = [](juce::Label &label) {
        label.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(constants::kDefaultLabelAlpha));
        label.setJustificationType(juce::Justification::topLeft);
    };

    importSourceButton_.setTooltip("Import source files, or drop them onto the Import tab.");
    loadQueuedSourceButton_.setTooltip("Activate the next queued source.");
    clearImportButton_.setTooltip("Clear active source and queued sources.");
    deleteRecentButton_.setTooltip("Delete the selected recent source entry.");
    importUseRegionToggle_.setTooltip("Constrain Analyze to the selected waveform region.");
    presetRangeLockToggle_.setTooltip("Keep selected preset duration (15s/30s/60s) while moving region markers.");
    importResetRegionButton_.setTooltip("Reset analysis region to full source duration.");
    region15sButton_.setTooltip("Set region duration to 15 seconds.");
    region30sButton_.setTooltip("Set region duration to 30 seconds.");
    region60sButton_.setTooltip("Set region duration to 60 seconds.");
    goToStartButton_.setTooltip("Navigate to region start.");
    goToEndButton_.setTooltip("Navigate to region end.");
    fitFullFileButton_.setTooltip("Fit the complete source waveform in view.");
    fitRegionButton_.setTooltip("Fit the selected analysis region in view.");

    importRecentListLabel_.setText("Recent Sources (click to activate)", juce::dontSendNotification);
    importQueueListLabel_.setText("Queued Sources", juce::dontSendNotification);
    importActiveSourceInfo_.setText("Active source: none", juce::dontSendNotification);
    importRegionInfo_.setText("Analysis region: full file", juce::dontSendNotification);
    setupLabel(importStatus_);
    setupLabel(importActiveSourceInfo_);
    setupLabel(importRegionInfo_);
    setupLabel(importRecentListLabel_);
    setupLabel(importQueueListLabel_);

    addAndMakeVisible(importStatus_);
    addAndMakeVisible(importSourceButton_);
    addAndMakeVisible(loadQueuedSourceButton_);
    addAndMakeVisible(clearImportButton_);
    addAndMakeVisible(deleteRecentButton_);
    addAndMakeVisible(importUseRegionToggle_);
    addAndMakeVisible(presetRangeLockToggle_);
    addAndMakeVisible(importResetRegionButton_);
    addAndMakeVisible(region15sButton_);
    addAndMakeVisible(region30sButton_);
    addAndMakeVisible(region60sButton_);
    addAndMakeVisible(goToStartButton_);
    addAndMakeVisible(goToEndButton_);
    addAndMakeVisible(fitFullFileButton_);
    addAndMakeVisible(fitRegionButton_);
    addAndMakeVisible(importActiveSourceInfo_);
    addAndMakeVisible(importRegionInfo_);
    addAndMakeVisible(importRecentListLabel_);
    addAndMakeVisible(importQueueListLabel_);
    addAndMakeVisible(recentFilesList_);
    addAndMakeVisible(queuedFilesList_);
    addAndMakeVisible(importFrameView_);
}

void ImportView::wireInternalSignals()
{
    importSourceButton_.onClick = [this]() {
        if (onSourceButtonClicked)
            onSourceButtonClicked();
    };

    loadQueuedSourceButton_.onClick = [this]() {
        if (onQueuedSourceActivated)
            onQueuedSourceActivated();
    };

    clearImportButton_.onClick = [this]() {
        if (onClearClicked)
            onClearClicked();
    };

    deleteRecentButton_.onClick = [this]() {
        if (onDeleteRecentClicked)
            onDeleteRecentClicked();
    };

    importUseRegionToggle_.onClick = [this]() {
        if (onUseRegionToggled)
            onUseRegionToggled(importUseRegionToggle_.getToggleState());
    };

    presetRangeLockToggle_.onClick = [this]() {
        if (onPresetRangeLockToggled)
            onPresetRangeLockToggled(presetRangeLockToggle_.getToggleState());
    };

    importResetRegionButton_.onClick = [this]() {
        if (onResetRegionClicked)
            onResetRegionClicked();
    };

    region15sButton_.onClick = [this]() {
        if (onRegion15sClicked)
            onRegion15sClicked();
    };

    region30sButton_.onClick = [this]() {
        if (onRegion30sClicked)
            onRegion30sClicked();
    };

    region60sButton_.onClick = [this]() {
        if (onRegion60sClicked)
            onRegion60sClicked();
    };

    goToStartButton_.onClick = [this]() {
        if (onGoToRegionStartClicked)
            onGoToRegionStartClicked();
    };

    goToEndButton_.onClick = [this]() {
        if (onGoToRegionEndClicked)
            onGoToRegionEndClicked();
    };

    fitFullFileButton_.onClick = [this]() {
        if (onFitFullFileClicked)
            onFitFullFileClicked();
    };

    fitRegionButton_.onClick = [this]() {
        if (onFitRegionClicked)
            onFitRegionClicked();
    };

}

void ImportView::resized()
{
    const auto row = core::constants::kUiLayoutRowHeight;
    const auto gap = core::constants::kUiLayoutGap;
    auto bounds = getLocalBounds();

    auto sidebar = bounds.removeFromLeft(
        std::clamp(bounds.getWidth() / kSidebarWidthDivisor, kSidebarMinWidth, kSidebarMaxWidth));
    bounds.removeFromLeft(kSectionGap);
    importSourceButton_.setBounds(sidebar.removeFromTop(kPrimaryButtonHeight));
    sidebar.removeFromTop(kSectionGap);
    const auto listsHeight = std::max(0, sidebar.getHeight() - kSidebarFixedRows * (row + gap));
    const auto recentHeight = listsHeight * kRecentListShare / kListShareTotal;
    importRecentListLabel_.setBounds(sidebar.removeFromTop(row));
    recentFilesList_.setBounds(sidebar.removeFromTop(recentHeight));
    sidebar.removeFromTop(gap);
    deleteRecentButton_.setBounds(sidebar.removeFromTop(row));
    sidebar.removeFromTop(kSectionGap);
    importQueueListLabel_.setBounds(sidebar.removeFromTop(row));
    loadQueuedSourceButton_.setBounds(sidebar.removeFromBottom(row));
    sidebar.removeFromBottom(gap);
    queuedFilesList_.setBounds(sidebar);

    importStatus_.setBounds(bounds.removeFromTop(row));
    bounds.removeFromTop(gap);
    auto sourceRow = bounds.removeFromTop(row);
    clearImportButton_.setBounds(sourceRow.removeFromRight(std::min(kImportRegionResetWidth, sourceRow.getWidth())));
    sourceRow.removeFromRight(kSectionGap);
    importActiveSourceInfo_.setBounds(sourceRow);
    bounds.removeFromTop(gap);

    importRegionInfo_.setBounds(bounds.removeFromBottom(row));
    bounds.removeFromBottom(gap);
    auto regionRow2 = bounds.removeFromBottom(row);
    bounds.removeFromBottom(gap);
    auto regionRow1 = bounds.removeFromBottom(row);
    bounds.removeFromBottom(gap);
    importFrameView_.setBounds(bounds);

    const auto place = [](juce::Rectangle<int> &line, juce::Component &component, const int width) {
        component.setBounds(line.removeFromLeft(std::min(width, line.getWidth())));
        line.removeFromLeft(kSectionGap);
    };
    place(regionRow1, importUseRegionToggle_, kImportRegionToggleWidth);
    place(regionRow1, presetRangeLockToggle_, kPresetRangeLockWidth);
    place(regionRow1, importResetRegionButton_, kImportRegionResetWidth);
    place(regionRow2, region15sButton_, kPresetButtonWidth);
    place(regionRow2, region30sButton_, kPresetButtonWidth);
    place(regionRow2, region60sButton_, kPresetButtonWidth);
    place(regionRow2, goToStartButton_, kNavButtonWidth);
    place(regionRow2, goToEndButton_, kNavButtonWidth);
    place(regionRow2, fitFullFileButton_, kFitFullFileButtonWidth);
    place(regionRow2, fitRegionButton_, kFitRegionButtonWidth);
}

void ImportView::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colours::transparentBlack);
}

void ImportView::setSourceInfo(const std::string &info)
{
    importActiveSourceInfo_.setText(info, juce::dontSendNotification);
}

void ImportView::setRegionInfo(const std::string &info)
{
    importRegionInfo_.setText(info, juce::dontSendNotification);
}

void ImportView::setStatus(const std::string &status)
{
    importStatus_.setText(status, juce::dontSendNotification);
}

void ImportView::setRecentFilesModel(juce::ListBoxModel *model)
{
    recentFilesList_.setModel(model);
}

void ImportView::setQueuedFilesModel(juce::ListBoxModel *model)
{
    queuedFilesList_.setModel(model);
}

void ImportView::setUseRegionToggleState(bool enabled)
{
    showToggleState(importUseRegionToggle_, enabled);
}

void ImportView::setPresetRangeLockToggleState(bool enabled)
{
    showToggleState(presetRangeLockToggle_, enabled);
}

void ImportView::refreshFileLists()
{
    recentFilesList_.updateContent();
    queuedFilesList_.updateContent();
    recentFilesList_.repaint();
    queuedFilesList_.repaint();
}

void ImportView::triggerImportSourceClick()
{
    importSourceButton_.triggerClick();
}

void ImportView::setImportActionsEnabled(bool canImport, bool canActivateQueue, bool canClear, bool canDeleteRecent,
                                         bool canToggleRegion, bool canResetRegion)
{
    importSourceButton_.setEnabled(canImport);
    loadQueuedSourceButton_.setEnabled(canActivateQueue);
    clearImportButton_.setEnabled(canClear);
    deleteRecentButton_.setEnabled(canDeleteRecent);
    importUseRegionToggle_.setEnabled(canToggleRegion);
    presetRangeLockToggle_.setEnabled(canToggleRegion);
    importResetRegionButton_.setEnabled(canResetRegion);
    region15sButton_.setEnabled(canResetRegion);
    region30sButton_.setEnabled(canResetRegion);
    region60sButton_.setEnabled(canResetRegion);
    fitFullFileButton_.setEnabled(canResetRegion);
    fitRegionButton_.setEnabled(canResetRegion);
}

}
