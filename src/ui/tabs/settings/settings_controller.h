// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_SETTINGS_SETTINGS_CONTROLLER_H
#define DAVID303TTL_WFCTTL_UI_TABS_SETTINGS_SETTINGS_CONTROLLER_H

namespace david303ttl::wfcTTL::ui {
struct MainPanel;
}

namespace david303ttl::wfcTTL::ui::settings {

class SettingsView;

class SettingsController
{
  public:
    SettingsController(SettingsView &view, MainPanel &panel);

    void initialize();
    void refreshView();

  private:
    void handleOutputDeviceChanged(int itemId);

    SettingsView &view_;
    MainPanel &panel_;
};

}

#endif
