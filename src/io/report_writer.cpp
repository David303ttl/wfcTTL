// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "io/report_writer.h"

#include <cmath>
#include <limits>
#include <string_view>
#include <vector>

#include <windows.h>

#include "core/json.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::io {

namespace {
constexpr wchar_t kReportFileName[] = L"pipeline_report.json";

[[nodiscard]] bool isValidUtf8(const std::string_view text) noexcept
{
    if (text.empty())
    {
        return true;
    }
    if (text.size() > static_cast<size_t>((std::numeric_limits<int>::max)()))
    {
        return false;
    }

    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0) >
           0;
}
}

core::Result<std::filesystem::path> ReportWriter::write(const std::filesystem::path &targetDir,
                                                        const ReportData &report) const
{
    if (!isValidUtf8(report.runId))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Report run_id must contain valid UTF-8."};
    }
    if (!isValidUtf8(report.sessionId))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Report session_id must contain valid UTF-8."};
    }
    if (!isValidUtf8(report.exportId))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Report export_id must contain valid UTF-8."};
    }
    if (!isValidUtf8(report.terminalState))
    {
        return core::Error{core::ErrorCode::InvalidArgument, "Report terminal_state must contain valid UTF-8."};
    }
    for (const auto &stage : report.stageTimings)
    {
        if (!isValidUtf8(stage.stageName))
        {
            return core::Error{core::ErrorCode::InvalidArgument, "Report stage name must contain valid UTF-8."};
        }
        if (!std::isfinite(stage.elapsedMs))
        {
            return core::Error{core::ErrorCode::InvalidArgument, "Report stage elapsed_ms must be finite."};
        }
    }
    for (const auto &warning : report.warnings)
    {
        if (!isValidUtf8(warning))
        {
            return core::Error{core::ErrorCode::InvalidArgument, "Report warning must contain valid UTF-8."};
        }
    }

    if (!core::storage::ensureDirectory(targetDir, core::ErrorCode::StorageCommitFailed))
    {
        return core::makeError(core::ErrorCode::StorageCommitFailed);
    }

    namespace json = core::json;
    std::vector<juce::var> stages;
    for (const auto &stage : report.stageTimings)
    {
        auto item = json::makeObject();
        json::set(item, "stage", json::text(stage.stageName));
        json::set(item, "elapsed_ms", stage.elapsedMs);
        stages.push_back(std::move(item));
    }
    std::vector<juce::var> warnings;
    for (const auto &warning : report.warnings)
    {
        warnings.push_back(json::text(warning));
    }

    auto root = json::makeObject();
    json::set(root, "run_id", json::text(report.runId));
    json::set(root, "session_id", json::text(report.sessionId));
    json::set(root, "export_id", json::text(report.exportId));
    json::set(root, "terminal_state", json::text(report.terminalState));
    json::set(root, "determinism_verified", report.determinismVerified);
    json::set(root, "stage_timings", json::array(std::move(stages)));
    json::set(root, "warnings", json::array(std::move(warnings)));

    const auto outPath = targetDir / kReportFileName;
    if (!core::storage::writeUtf8NoBom(outPath, json::writeDocument(root), core::ErrorCode::StorageCommitFailed))
    {
        return core::makeError(core::ErrorCode::StorageCommitFailed);
    }
    return outPath;
}

}
