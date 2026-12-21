// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/detect/cycle_grid.h"

#include <algorithm>

#include "core/constants.h"
#include "ui/dark_theme.h"

namespace david303ttl::wfcTTL::ui::detect {

namespace {
constexpr int kMinCellWidth = 112;
constexpr int kCellInset = 2;
constexpr float kHoverHighlightAlpha = 0.25f;
}

class CycleGrid::Row final : public juce::Component
{
    class CycleButton final : public juce::TextButton
    {
      public:
        explicit CycleButton(CycleGrid &grid) : grid_(grid)
        {
            setWantsKeyboardFocus(false);
            setMouseClickGrabsKeyboardFocus(false);
            setToggleable(true);
        }

        void setCycle(const int index)
        {
            index_ = index;
            setButtonText(juce::String(grid_.labels_[static_cast<size_t>(index)]));
            setToggleState(grid_.isSelected ? grid_.isSelected(index) : index == grid_.selectedCycleIndex_,
                           juce::dontSendNotification);
            if (grid_.cellTooltip)
                setTooltip(grid_.cellTooltip(index));
        }

      private:
        void clicked() override
        {
            setToggleState(true, juce::dontSendNotification);
            if (grid_.isShowing())
            {
                grid_.grabKeyboardFocus();
            }
            grid_.selectCycle(index_);
        }

        void paintButton(juce::Graphics &g, const bool highlighted, const bool down) override
        {
            const auto bounds = getLocalBounds().reduced(kCellInset);
            if (getToggleState() || highlighted || down)
            {
                const auto alpha = (getToggleState() || down) ? constants::kListSelectionHighlightAlpha
                                                              : kHoverHighlightAlpha;
                g.setColour(theme::accent.withAlpha(alpha));
                g.fillRoundedRectangle(bounds.toFloat(), static_cast<float>(kCellInset));
            }

            g.setColour(findColour(juce::TextButton::textColourOffId));
            g.setFont(getLookAndFeel().getTextButtonFont(*this, getHeight()));
            g.drawText(getButtonText(), bounds.reduced(core::constants::kUiListTextInset, 0),
                       juce::Justification::centredLeft);
        }

        CycleGrid &grid_;
        int index_{};
    };

  public:
    void setCycles(CycleGrid &grid, const int row)
    {
        columns_ = grid.columns_;
        const auto start = row * columns_;
        const auto count = std::min(columns_, static_cast<int>(grid.labels_.size()) - start);
        while (buttons_.size() > count)
        {
            buttons_.removeLast();
        }
        while (buttons_.size() < count)
        {
            addAndMakeVisible(*buttons_.add(std::make_unique<CycleButton>(grid)));
        }
        for (int column = 0; column < count; ++column)
        {
            buttons_[column]->setCycle(start + column);
        }
        resized();
    }

  private:
    void resized() override
    {
        for (int column = 0; column < buttons_.size(); ++column)
        {
            const auto left = getWidth() * column / columns_;
            const auto right = getWidth() * (column + 1) / columns_;
            buttons_[column]->setBounds(left, 0, right - left, getHeight());
        }
    }

    juce::OwnedArray<CycleButton> buttons_;
    int columns_{1};
};

CycleGrid::CycleGrid()
{
    setTitle("Detected cycles");
    setWantsKeyboardFocus(true);
    rows_.setWantsKeyboardFocus(false);
    rows_.setRowHeight(core::constants::kUiLayoutRowHeight);
    rows_.setModel(this);
    addAndMakeVisible(rows_);
}

void CycleGrid::setCycles(const std::vector<std::string> &labels)
{
    if (labels_ == labels)
    {
        return;
    }

    labels_ = labels;
    if (selectedCycleIndex_ >= static_cast<int>(labels_.size()))
    {
        selectedCycleIndex_ = constants::kListNoSelection;
    }
    rows_.updateContent();
}

void CycleGrid::setSelectedCycleIndex(int index)
{
    if (index < 0 || index >= static_cast<int>(labels_.size()))
    {
        index = constants::kListNoSelection;
    }
    if (selectedCycleIndex_ == index)
    {
        return;
    }

    selectedCycleIndex_ = index;
    if (index >= 0)
    {
        rows_.scrollToEnsureRowIsOnscreen(index / columns_);
    }
    rows_.updateContent();
}

int CycleGrid::getNumRows()
{
    return static_cast<int>((labels_.size() + columns_ - 1) / columns_);
}

juce::Component *CycleGrid::refreshComponentForRow(const int row, bool, juce::Component *component)
{
    if (row < 0 || row >= getNumRows())
    {
        delete component;
        return nullptr;
    }

    auto *cycleRow = component != nullptr ? static_cast<Row *>(component) : new Row();
    cycleRow->setCycles(*this, row);
    return cycleRow;
}

void CycleGrid::resized()
{
    auto &viewport = *rows_.getViewport();
    const auto rowHeight = rows_.getRowHeight();
    const auto scrollY = viewport.getViewPositionY();
    const auto firstVisibleCycle = (scrollY / rowHeight) * columns_;
    const auto selectedWasVisible =
        selectedCycleIndex_ >= 0 &&
        rows_.getLocalBounds().contains(rows_.getRowPosition(selectedCycleIndex_ / columns_, true).getCentre());
    const auto columns = std::max(1, (getWidth() - viewport.getScrollBarThickness()) / kMinCellWidth);

    rows_.setBounds(getLocalBounds());
    if (columns != columns_)
    {
        columns_ = columns;
        rows_.updateContent();
        viewport.setViewPosition(0, firstVisibleCycle / columns_ * rowHeight + scrollY % rowHeight);
    }
    if (selectedWasVisible)
    {
        rows_.scrollToEnsureRowIsOnscreen(selectedCycleIndex_ / columns_);
    }
}

void CycleGrid::paintOverChildren(juce::Graphics &g)
{
    if (hasKeyboardFocus(false))
    {
        g.setColour(theme::accent);
        g.drawRect(getLocalBounds());
    }
}

void CycleGrid::selectCycle(const int index)
{
    setSelectedCycleIndex(index);
    if (onCycleSelected)
    {
        onCycleSelected(index);
    }
}

bool CycleGrid::keyPressed(const juce::KeyPress &key)
{
    if (labels_.empty() || key.getModifiers().isAnyModifierKeyDown())
    {
        return false;
    }

    const auto pageSize = std::max(1, rows_.getHeight() / rows_.getRowHeight()) * columns_;
    const auto lastIndex = static_cast<int>(labels_.size()) - 1;
    const auto code = key.getKeyCode();
    auto index = selectedCycleIndex_;
    if (code == juce::KeyPress::leftKey)
    {
        --index;
    }
    else if (code == juce::KeyPress::rightKey)
    {
        ++index;
    }
    else if (code == juce::KeyPress::upKey)
    {
        if (index >= columns_)
        {
            index -= columns_;
        }
    }
    else if (code == juce::KeyPress::downKey)
    {
        if (index >= 0 && index / columns_ < lastIndex / columns_)
        {
            index += columns_;
        }
    }
    else if (code == juce::KeyPress::pageUpKey)
    {
        index -= pageSize;
    }
    else if (code == juce::KeyPress::pageDownKey)
    {
        index = index < 0 ? 0 : index + pageSize;
    }
    else if (code == juce::KeyPress::homeKey)
    {
        index = 0;
    }
    else if (code == juce::KeyPress::endKey)
    {
        index = lastIndex;
    }
    else
    {
        return false;
    }

    index = std::clamp(index, 0, lastIndex);
    if (index != selectedCycleIndex_)
    {
        selectCycle(index);
    }
    return true;
}

}
