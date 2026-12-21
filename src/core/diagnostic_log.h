// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_DIAGNOSTIC_LOG_H
#define DAVID303TTL_WFCTTL_CORE_DIAGNOSTIC_LOG_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace david303ttl::wfcTTL::core::diagnostics {

enum class Level
{
    Info,
    Warning,
    Error
};

inline constexpr std::uintmax_t kMaxFileBytes = 1U << 20;

[[nodiscard]] std::filesystem::path logFilePath(const std::filesystem::path &dataRoot);

void open(const std::filesystem::path &dataRoot);

void write(Level level, std::string_view component, std::string_view message);

[[nodiscard]] std::string pathLabel(const std::filesystem::path &path);

}

#endif
