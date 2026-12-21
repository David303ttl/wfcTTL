// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_FOLDER_REVEAL_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_FOLDER_REVEAL_H

#include <filesystem>

namespace david303ttl::wfcTTL::ui::helpers {

void revealFolderOrExplain(const std::filesystem::path &folder, const char *missingTitle, const char *missingPrefix);

}

#endif
