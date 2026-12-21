// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_WORKFLOW_MESSAGE_CALLBACK_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_WORKFLOW_MESSAGE_CALLBACK_H

#include <utility>

#include <juce_gui_basics/juce_gui_basics.h>

namespace david303ttl::wfcTTL::ui::operations {

template <typename Component, typename Callback>
[[nodiscard]] auto makeWorkflowMessageCallback(Component &owner, Callback callback)
{
    return [owner = juce::Component::SafePointer<Component>(&owner), callback = std::move(callback)](auto result) {
        juce::MessageManager::callAsync([owner, callback, result = std::move(result)]() mutable {
            if (auto *component = owner.getComponent())
            {
                callback(*component, std::move(result));
            }
        });
    };
}

}

#endif
