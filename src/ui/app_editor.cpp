// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/app_editor.h"

#include "ui/main-panel.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr int kMainBoundsInset = 6;
}

AppEditor::AppEditor(const app::HostAudio hostAudio, const std::filesystem::path &dataRootOverride)
    : previewHostAudio(hostAudio)
{
    setTitle("wfcTTL");
    setAccessible(true);
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setLookAndFeel(&lookAndFeel);

    mainPanel = std::make_unique<MainPanel>(*this, dataRootOverride);
    addAndMakeVisible(*mainPanel);
    tooltipWindow = std::make_unique<juce::TooltipWindow>(this);

    setSize(kDefaultWidthPx, kDefaultHeightPx);
}

AppEditor::~AppEditor()
{
    setLookAndFeel(nullptr);
}

void AppEditor::paint(juce::Graphics &g) { g.fillAll(theme::background); }

void AppEditor::resized()
{
    mainPanel->setBounds(getLocalBounds().reduced(kMainBoundsInset));
}

bool AppEditor::keyPressed(const juce::KeyPress &key)
{
    return mainPanel != nullptr && mainPanel->handleKeyPress(key);
}

void AppEditor::requestQuit() { juce::JUCEApplicationBase::quit(); }

void AppEditor::visibilityChanged() { focusMainPanelIfShowing(); }

void AppEditor::parentHierarchyChanged() { focusMainPanelIfShowing(); }

void AppEditor::focusMainPanelIfShowing()
{
    if (isVisible() && isShowing())
    {
        mainPanel->setWantsKeyboardFocus(true);
        mainPanel->grabKeyboardFocus();
    }
}

}
