// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_FOCUS_OUTLINE_H
#define DAVID303TTL_WFCTTL_UI_FOCUS_OUTLINE_H

#include <juce_gui_basics/juce_gui_basics.h>

namespace david303ttl::wfcTTL::ui {

class FocusOutline : public juce::Component, private juce::FocusChangeListener
{
  public:
    FocusOutline();
    ~FocusOutline() override;

    [[nodiscard]] juce::Rectangle<int> outlinedArea() const;

    void paint(juce::Graphics &g) override;

  private:
    void globalFocusChanged(juce::Component *focusedComponent) override;
};

}

#endif
