// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_IO_REPORT_WRITER_H
#define DAVID303TTL_WFCTTL_IO_REPORT_WRITER_H

#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"

namespace david303ttl::wfcTTL::io {

struct ReportStageTiming
{
    std::string stageName;
    double elapsedMs{0.0};
};

struct ReportData
{
    std::string runId;
    std::string sessionId;
    std::string exportId;
    std::string terminalState;
    bool determinismVerified{false};
    std::vector<ReportStageTiming> stageTimings;
    std::vector<std::string> warnings;
};

class ReportWriter
{
  public:
    [[nodiscard]] core::Result<std::filesystem::path> write(const std::filesystem::path &targetDir,
                                                            const ReportData &report) const;
};

}

#endif
