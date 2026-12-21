// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/detect/detect_view.h"

namespace david303ttl::wfcTTL::ui::detect {

DetectView::DetectView()
{
    setupWidgets();
    wireInternalSignals();
}

void DetectView::paint(juce::Graphics &g)
{
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
}

}
