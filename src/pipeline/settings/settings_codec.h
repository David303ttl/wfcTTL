// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_SETTINGS_CODEC_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_SETTINGS_CODEC_H

#include <optional>
#include <string>
#include <string_view>

#include "pipeline/settings.h"

namespace david303ttl::wfcTTL::pipeline::settings {

[[nodiscard]] std::string writeSettings(const SettingsData &settings);

[[nodiscard]] std::optional<SettingsData> readSettings(std::string_view text, LoadDiagnostics &diagnostics);

[[nodiscard]] std::string writePreset(const Settings &preset);
[[nodiscard]] std::optional<Settings> readPreset(std::string_view text, std::string &error);

}

#endif
