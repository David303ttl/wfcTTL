// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_DETECT_CYCLE_GRID_H
#define DAVID303TTL_WFCTTL_UI_TABS_DETECT_CYCLE_GRID_H

#include <functional>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/ui_constants.h"

namespace david303ttl::wfcTTL::ui::detect {

class CycleGrid final : public juce::Component, private juce::ListBoxModel
{
  public:
    CycleGrid();

    void setCycles(const std::vector<std::string> &labels);
    void setSelectedCycleIndex(int index);
    [[nodiscard]] int selectedCycleIndex() const noexcept { return selectedCycleIndex_; }

    std::function<void(int)> onCycleSelected;
    std::function<bool(int)> isSelected;
    std::function<juce::String(int)> cellTooltip;
    void refreshSelection() { rows_.updateContent(); }

    bool keyPressed(const juce::KeyPress &key) override;

  private:
    class Row;

    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics &, int, int, bool) override {}
    juce::Component *refreshComponentForRow(int row, bool, juce::Component *component) override;
    void resized() override;
    void paintOverChildren(juce::Graphics &g) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    void selectCycle(int index);

    std::vector<std::string> labels_;
    int columns_{1};
    int selectedCycleIndex_{constants::kListNoSelection};
    juce::ListBox rows_;
};

}

#endif
