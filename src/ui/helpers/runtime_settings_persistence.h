// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_RUNTIME_SETTINGS_PERSISTENCE_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_RUNTIME_SETTINGS_PERSISTENCE_H


namespace david303ttl::wfcTTL::ui {
struct MainPanel;

namespace helpers {

struct RuntimeSettingsPersistence
{
    static void loadUserSettings(MainPanel &panel);
    static void persistUserSettings(MainPanel &panel, bool force);
};

}
}

#endif
