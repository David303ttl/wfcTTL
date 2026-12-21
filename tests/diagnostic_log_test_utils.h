// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_TESTS_DIAGNOSTIC_LOG_TEST_UTILS_H
#define DAVID303TTL_WFCTTL_TESTS_DIAGNOSTIC_LOG_TEST_UTILS_H

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/diagnostic_log.h"

namespace wfcttl::tests {

class ScopedLogTarget
{
  public:
    explicit ScopedLogTarget(const std::filesystem::path &dataRoot) { david303ttl::wfcTTL::core::diagnostics::open(dataRoot); }
    ~ScopedLogTarget() { david303ttl::wfcTTL::core::diagnostics::open({}); }
    ScopedLogTarget(const ScopedLogTarget &) = delete;
    ScopedLogTarget &operator=(const ScopedLogTarget &) = delete;
};

[[nodiscard]] inline std::vector<std::string> readLogLines(const std::filesystem::path &dataRoot)
{
    std::vector<std::string> lines;
    std::ifstream stream(david303ttl::wfcTTL::core::diagnostics::logFilePath(dataRoot), std::ios::binary);
    for (std::string line; std::getline(stream, line);)
    {
        lines.push_back(line);
    }
    return lines;
}

}

#endif
