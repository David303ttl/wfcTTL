// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace david303ttl::wfcTTL::ui::theme {
inline const juce::Colour background{0xff181c21};
inline const juce::Colour surface{0xff222830};
inline const juce::Colour input{0xff151a1f};
inline const juce::Colour border{0xff46515d};
inline const juce::Colour text{0xffe6edf0};
inline const juce::Colour accent{0xff55c2b5};
inline const juce::Colour selectionHighlight{0xff27685f};

inline void apply(juce::LookAndFeel &look)
{
    look.setColour(juce::ResizableWindow::backgroundColourId, background);
    look.setColour(juce::TextButton::buttonColourId, surface);
    look.setColour(juce::TextButton::buttonOnColourId, selectionHighlight);
    look.setColour(juce::TextButton::textColourOffId, text);
    look.setColour(juce::TextButton::textColourOnId, text);
    look.setColour(juce::ToggleButton::textColourId, text);
    look.setColour(juce::ToggleButton::tickColourId, accent);
    look.setColour(juce::Label::textColourId, text);
    look.setColour(juce::TextEditor::backgroundColourId, input);
    look.setColour(juce::TextEditor::textColourId, text);
    look.setColour(juce::TextEditor::outlineColourId, border);
    look.setColour(juce::TextEditor::focusedOutlineColourId, accent);
    look.setColour(juce::TextEditor::highlightColourId, selectionHighlight);
    look.setColour(juce::TextEditor::highlightedTextColourId, text);
    look.setColour(juce::CaretComponent::caretColourId, accent);
    look.setColour(juce::ComboBox::backgroundColourId, input);
    look.setColour(juce::ComboBox::textColourId, text);
    look.setColour(juce::ComboBox::outlineColourId, border);
    look.setColour(juce::ComboBox::arrowColourId, accent);
    look.setColour(juce::ListBox::backgroundColourId, input);
    look.setColour(juce::ListBox::outlineColourId, border);
    look.setColour(juce::ScrollBar::thumbColourId, juce::Colour{0xff596974});
    look.setColour(juce::Slider::thumbColourId, accent);
    look.setColour(juce::Slider::trackColourId, accent);
    look.setColour(juce::Slider::backgroundColourId, border);
    look.setColour(juce::PopupMenu::backgroundColourId, surface);
    look.setColour(juce::PopupMenu::textColourId, text);
    look.setColour(juce::PopupMenu::headerTextColourId, text);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, selectionHighlight);
    look.setColour(juce::PopupMenu::highlightedTextColourId, text);
    look.setColour(juce::TooltipWindow::backgroundColourId, surface);
    look.setColour(juce::TooltipWindow::textColourId, text);
    look.setColour(juce::TooltipWindow::outlineColourId, border);
}

struct LookAndFeel : juce::LookAndFeel_V4
{
    LookAndFeel() { apply(*this); }
};
}
