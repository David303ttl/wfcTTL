// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/layout/layout_manager.h"

#include <algorithm>

namespace david303ttl::wfcTTL::ui::layout {
namespace {
constexpr int kMinLayoutExtent = 1;
constexpr int kSingleGapCount = 1;
constexpr int kHalfDivisor = 2;
}

juce::Rectangle<int> LayoutManager::takeRow(juce::Rectangle<int> &inner, const int height)
{
    auto row = inner.removeFromTop(height);
    inner.removeFromTop(core::constants::kUiLayoutGap);
    return row;
}

void LayoutManager::layoutEqualRow(juce::Rectangle<int> row, const std::vector<juce::Component *> &components,
                                   const int gap)
{
    if (components.empty())
    {
        return;
    }

    const auto gaps = static_cast<int>(components.size()) - kSingleGapCount;
    const auto width = std::max(kMinLayoutExtent, (row.getWidth() - (gaps * gap)) / static_cast<int>(components.size()));
    for (size_t index = 0; index < components.size(); ++index)
    {
        auto *component = components[index];
        if (component == nullptr)
        {
            continue;
        }

        if (index + 1U == components.size())
        {
            component->setBounds(row);
        }
        else
        {
            component->setBounds(row.removeFromLeft(width));
            row.removeFromLeft(gap);
        }
    }
}

void LayoutManager::splitVerticalRemainder(juce::Rectangle<int> &inner, juce::Component &top, juce::Component &bottom,
                                           const int topMinimum, const int bottomMinimum)
{
    if (inner.getHeight() <= 0)
    {
        top.setBounds({});
        bottom.setBounds({});
        return;
    }

    auto topHeight = std::max(topMinimum, (inner.getHeight() - core::constants::kUiLayoutGap) / kHalfDivisor);
    topHeight = std::min(topHeight, inner.getHeight());
    auto topBounds = inner.removeFromTop(topHeight);
    if (inner.getHeight() > 0)
    {
        inner.removeFromTop(core::constants::kUiLayoutGap);
    }

    if (inner.getHeight() < bottomMinimum)
    {
        const auto required = bottomMinimum - inner.getHeight();
        const auto reclaim = std::min(required, std::max(0, topBounds.getHeight() - topMinimum));
        topBounds.setHeight(topBounds.getHeight() - reclaim);
        inner = inner.withY(inner.getY() - reclaim).withHeight(inner.getHeight() + reclaim);
    }

    top.setBounds(topBounds);
    bottom.setBounds(inner);
    inner = {};
}

}
