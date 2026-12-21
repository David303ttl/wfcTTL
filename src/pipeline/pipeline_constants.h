// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_PIPELINE_CONSTANTS_H
#define DAVID303TTL_WFCTTL_PIPELINE_PIPELINE_CONSTANTS_H

#include <filesystem>
#include <string_view>

#include "core/constants.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::pipeline::constants {

[[nodiscard]] inline std::filesystem::path makeJsonFileName(const std::string_view stem)
{
    auto fileName = core::storage::pathFromUtf8(stem);
    fileName.replace_extension(L".json");
    return fileName;
}

}

#endif
