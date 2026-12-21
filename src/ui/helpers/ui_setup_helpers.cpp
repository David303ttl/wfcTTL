// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/ui_setup_helpers.h"

namespace david303ttl::wfcTTL::ui::helpers {

void UiSetupHelpers::configureSlider(juce::Slider &slider, const SliderSetup &setup)
{
    slider.setSliderStyle(setup.sliderStyle);
    slider.setTextBoxStyle(setup.textBoxPosition, setup.textBoxEditable, setup.textBoxWidth, setup.textBoxHeight);
    slider.setRange(setup.minValue, setup.maxValue, setup.stepValue);
    if (setup.name != nullptr)
    {
        slider.setName(setup.name);
    }
    if (setup.tooltip != nullptr)
    {
        slider.setTooltip(setup.tooltip);
    }
    if (setup.scrollWheelEnabled.has_value())
    {
        slider.setScrollWheelEnabled(*setup.scrollWheelEnabled);
    }
}

static void applyComboBoxSetup(juce::ComboBox &comboBox, const ComboBoxSetup &setup)
{
    if (setup.name != nullptr)
    {
        comboBox.setName(setup.name);
    }
    if (setup.tooltip != nullptr)
    {
        comboBox.setTooltip(setup.tooltip);
    }
    if (setup.scrollWheelEnabled.has_value())
    {
        comboBox.setScrollWheelEnabled(*setup.scrollWheelEnabled);
    }
    if (setup.selectedId.has_value())
    {
        comboBox.setSelectedId(*setup.selectedId, juce::dontSendNotification);
    }
}

void UiSetupHelpers::configureComboBox(juce::ComboBox &comboBox, std::initializer_list<ComboItem> items,
                                       const ComboBoxSetup &setup)
{
    for (const auto &item : items)
    {
        comboBox.addItem(item.text, item.id);
    }
    applyComboBoxSetup(comboBox, setup);
}

void UiSetupHelpers::configureIntegerComboBox(juce::ComboBox &comboBox, std::span<const int> values,
                                              const ComboBoxSetup &setup)
{
    for (const auto value : values)
    {
        comboBox.addItem(juce::String(value), value);
    }
    applyComboBoxSetup(comboBox, setup);
}

}
