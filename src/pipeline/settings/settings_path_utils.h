// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_SETTINGS_PATH_UTILS_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_SETTINGS_PATH_UTILS_H

#include <filesystem>

namespace david303ttl::wfcTTL::pipeline::settings {

[[nodiscard]] std::filesystem::path normalizePersistedPath(const std::filesystem::path& path);

[[nodiscard]] std::filesystem::path sanitizeFolderPath(const std::filesystem::path& path);

}

#endif
