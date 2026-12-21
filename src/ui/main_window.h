// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_MAIN_WINDOW_H
#define DAVID303TTL_WFCTTL_UI_MAIN_WINDOW_H

#include <filesystem>

#include <juce_gui_basics/juce_gui_basics.h>

namespace david303ttl::wfcTTL::ui {

class MainWindow final : public juce::DocumentWindow
{
  public:
    explicit MainWindow(const juce::String &title);
    ~MainWindow() override;

    void closeButtonPressed() override;

  private:
    void saveWindowState();

    std::filesystem::path windowStatePath_;
};

}

#endif
