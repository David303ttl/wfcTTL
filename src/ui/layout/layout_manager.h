// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_LAYOUT_LAYOUT_MANAGER_H
#define DAVID303TTL_WFCTTL_UI_LAYOUT_LAYOUT_MANAGER_H

#include "core/constants.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace david303ttl::wfcTTL::ui::layout {
struct LayoutManager
{
    static juce::Rectangle<int> takeRow(juce::Rectangle<int> &inner,
                                        int height = core::constants::kUiLayoutRowHeight);
    static void layoutEqualRow(juce::Rectangle<int> row, const std::vector<juce::Component *> &components, int gap);
    static void splitVerticalRemainder(juce::Rectangle<int> &inner, juce::Component &top, juce::Component &bottom,
                                       int topMinimum, int bottomMinimum);
};
}

#endif
