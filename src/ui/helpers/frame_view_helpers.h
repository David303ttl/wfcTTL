// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_FRAME_VIEW_HELPERS_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_FRAME_VIEW_HELPERS_H

#include <filesystem>
#include <vector>

namespace david303ttl::wfcTTL::ui {
class FrameViewComponent;
struct MainPanel;

namespace helpers {

namespace detail {
void buildTiledCycle(std::vector<float> sourceCycle, std::vector<float> &displayCycle, std::vector<int> &cycleBoundaries);
}

struct FrameViewHelpers
{
    static void clearFrameViews(MainPanel &panel);
    static void refreshScopeFromFocus(MainPanel &panel, FrameViewComponent &view, int &lastScopeCycleId,
                                      std::filesystem::path &lastScopeSourcePath, bool resetViewportAfterRender);
    static void refreshDetectScopeFromFocus(MainPanel &panel);
    static void refreshLibraryScopeFromFocus(MainPanel &panel);
    static void refreshExportChainView(MainPanel &panel);
};

}
}

#endif
