// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_APP_EDITOR_H
#define DAVID303TTL_WFCTTL_UI_APP_EDITOR_H

#include <filesystem>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "app/preview_controller.h"
#include "ui/dark_theme.h"

namespace david303ttl::wfcTTL::ui {

struct MainPanel;

struct AppEditor : juce::Component
{
    static constexpr int kDefaultWidthPx = 1120;
    static constexpr int kDefaultHeightPx = 900;

    explicit AppEditor(app::HostAudio previewHostAudio = app::HostAudio::Open,
                       const std::filesystem::path &dataRootOverride = {});
    ~AppEditor() override;

    void paint(juce::Graphics &g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &key) override;
    void visibilityChanged() override;
    void parentHierarchyChanged() override;

    void requestQuit();

    app::HostAudio previewHostAudio;
    theme::LookAndFeel lookAndFeel;
    std::unique_ptr<MainPanel> mainPanel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

  private:
    void focusMainPanelIfShowing();
};

}

#endif
