// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_UI_SETUP_HELPERS_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_UI_SETUP_HELPERS_H

#include <initializer_list>
#include <optional>
#include <span>

#include <juce_gui_basics/juce_gui_basics.h>

namespace david303ttl::wfcTTL::ui::helpers {

struct SliderSetup
{
    double minValue;
    double maxValue;
    double stepValue;
    int textBoxWidth;
    int textBoxHeight;
    const char *name;
    const char *tooltip;
    juce::Slider::SliderStyle sliderStyle;
    juce::Slider::TextEntryBoxPosition textBoxPosition;
    bool textBoxEditable;
    std::optional<bool> scrollWheelEnabled;
};

struct ComboItem
{
    const char *text;
    int id;
};

struct ComboBoxSetup
{
    std::optional<int> selectedId;
    const char *name;
    const char *tooltip;
    std::optional<bool> scrollWheelEnabled;
};

struct UiSetupHelpers
{
    static void configureSlider(juce::Slider &slider, const SliderSetup &setup);

    static void configureComboBox(juce::ComboBox &comboBox, std::initializer_list<ComboItem> items,
                                  const ComboBoxSetup &setup);

    static void configureIntegerComboBox(juce::ComboBox &comboBox, std::span<const int> values,
                                         const ComboBoxSetup &setup);
};

}

#endif
