// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/focus_outline.h"

#include "ui/dark_theme.h"

namespace david303ttl::wfcTTL::ui {

namespace {
constexpr int kOutlineGap = 2;
constexpr float kOutlineThickness = 2.0f;
constexpr float kOutlineCornerRadius = 3.0f;
}

FocusOutline::FocusOutline()
{
    setInterceptsMouseClicks(false, false);
    setWantsKeyboardFocus(false);
    juce::Desktop::getInstance().addFocusChangeListener(this);
}

FocusOutline::~FocusOutline()
{
    juce::Desktop::getInstance().removeFocusChangeListener(this);
}

juce::Rectangle<int> FocusOutline::outlinedArea() const
{
    auto *parent = getParentComponent();
    auto *focused = juce::Component::getCurrentlyFocusedComponent();
    if (parent == nullptr || focused == nullptr || focused == parent || !parent->isParentOf(focused) ||
        !focused->isShowing())
    {
        return {};
    }
    return getLocalArea(focused, focused->getLocalBounds()).expanded(kOutlineGap).getIntersection(getLocalBounds());
}

void FocusOutline::paint(juce::Graphics &g)
{
    const auto area = outlinedArea();
    if (area.isEmpty())
    {
        return;
    }
    g.setColour(theme::accent);
    g.drawRoundedRectangle(area.toFloat().reduced(kOutlineThickness / 2.0f), kOutlineCornerRadius, kOutlineThickness);
}

void FocusOutline::globalFocusChanged(juce::Component *)
{
    toFront(false);
    repaint();
}

}
