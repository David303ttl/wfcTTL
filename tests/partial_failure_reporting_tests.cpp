// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <array>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>

#include <juce_core/juce_core.h>

#include "io/report_writer.h"
#include "pipeline/library/batch_operation_reporting.h"
#include "test_utils.h"

namespace david303ttl::wfcTTL::pipeline::tests {

using namespace BatchOperationReporting;

namespace {

void addResults(BatchOperationSummary &summary, const FileOperationStatus status,
                const int count, const std::string &prefix, const std::string &error = {})
{
    for (int i = 0; i < count; ++i)
    {
        summary.results.push_back({prefix + std::to_string(i) + ".wav", status, error});
    }
}

}

TEST_CASE("Partial failure reporting and ReportWriter", "[library_index][partial_failure][pipeline][report]")
{
    const auto requireSummary = [](const BatchOperationSummary &summary,
                                   std::initializer_list<std::string_view> present,
                                   std::initializer_list<std::string_view> absent) {
        const auto formatted = generatePartialSuccessSummary(summary);
        for (const auto fragment : present)
        {
            INFO(formatted << " missing " << fragment);
            REQUIRE(formatted.find(fragment) != std::string::npos);
        }
        for (const auto fragment : absent)
        {
            INFO(formatted << " contains " << fragment);
            REQUIRE(formatted.find(fragment) == std::string::npos);
        }
    };

    BatchOperationSummary allSuccess;
    allSuccess.totalFiles = 5;
    allSuccess.successfulFiles = 5;
    addResults(allSuccess, FileOperationStatus::SUCCESS, 5, "file_");
    requireSummary(allSuccess, {"Total files: 5", "Successful: 5"}, {"Failed:", "Errors:"});

    BatchOperationSummary partial;
    partial.totalFiles = 8;
    partial.successfulFiles = 5;
    partial.failedFiles = 2;
    partial.skippedFiles = 1;
    addResults(partial, FileOperationStatus::SUCCESS, 5, "file_");
    addResults(partial, FileOperationStatus::FAILED, 2, "failed_", "WRITE_FAILED");
    addResults(partial, FileOperationStatus::SKIPPED, 1, "skipped_", "Preflight check failed");
    requireSummary(partial, {"Total files: 8", "Successful: 5", "Failed: 2", "Skipped: 1", "Errors:"}, {});

    BatchOperationSummary truncated;
    truncated.totalFiles = 20;
    truncated.successfulFiles = 5;
    truncated.failedFiles = 15;
    addResults(truncated, FileOperationStatus::FAILED, 15, "failed_", "IO_ERROR");
    addResults(truncated, FileOperationStatus::SUCCESS, 5, "success_");
    requireSummary(truncated, {"Errors:", "... and", "more error(s)"}, {});

    BatchOperationSummary exportRun;
    exportRun.totalFiles = 3;
    exportRun.successfulFiles = 2;
    exportRun.failedFiles = 1;
    exportRun.results.push_back({"chains/c3_4_001.wav", FileOperationStatus::SUCCESS, {}});
    exportRun.results.push_back({"chains/c3_4_002.wav", FileOperationStatus::SUCCESS, {}});
    exportRun.results.push_back({"cycles/len367/cycle_000003.wav", FileOperationStatus::FAILED, "WRITE_FAILED"});
    requireSummary(exportRun, {"Successful: 2", "Failed: 1", "Failed to write"}, {});

    const auto requireMessage = [](const std::string &errorCode, const std::string &path,
                                   std::initializer_list<std::string_view> expectedFragments) {
        const auto message = categorizeErrorMessage(errorCode, path);
        for (const auto fragment : expectedFragments)
        {
            INFO(errorCode << " -> " << message << " missing " << fragment);
            REQUIRE(message.find(fragment) != std::string::npos);
        }
    };

    requireMessage("DISK_FULL", "/path/to/file.wav", {"Disk full", "Free up space"});
    requireMessage("PERMISSION_DENIED", "/path/to/file.wav",
                   {"Permission denied", "folder permissions", "file.wav"});
    requireMessage("PERMISSION_DENIED", "Users\\Test\\file.wav", {"Permission denied", "file.wav"});
    requireMessage("INVALID_PATH", "/invalid/path", {"Invalid path", "destination"});
    requireMessage("NETWORK_DISCONNECT", "/network/path/file.wav",
                   {"Network drive", "disconnected", "Reconnect"});
    requireMessage("IO_ERROR", "/path/to/file.wav", {"I/O error", "file system"});
    requireMessage("FILE_NOT_FOUND", "/path/to/missing.wav", {"not found", "missing.wav"});
    requireMessage("WRITE_FAILED", "/path/to/file.wav", {"Failed to write", "file.wav", "disk space"});
    requireMessage("UNKNOWN_ERROR", "/path/to/file.wav",
                   {"Operation failed", "file.wav", "UNKNOWN_ERROR"});

    const auto root = wfcttl::tests::uniqueTempRoot("report_writer");
    const david303ttl::wfcTTL::io::ReportWriter writer;
    david303ttl::wfcTTL::io::ReportData report;
    report.runId = "run \"one\"\\path\nnext";
    report.runId.push_back('\x01');
    report.runId += " Wroc\xC5\x82" "aw";
    report.sessionId = "session\tA";
    report.exportId = "export\\B";
    report.terminalState = "cancelled\nby user";
    report.determinismVerified = true;
    report.stageTimings.push_back({"analyze \"stage\"\\one", 1.25});
    report.warnings.push_back("warning\twith newline\nand slash \\");

    const auto written = writer.write(root, report);
    REQUIRE(written);
    const auto json = wfcttl::tests::readTextFile(written.value());

    juce::var parsed;
    const auto parseResult = juce::JSON::parse(juce::String::fromUTF8(json.data(), static_cast<int>(json.size())), parsed);
    REQUIRE_FALSE(parseResult.failed());
    REQUIRE(parsed.isObject());
    const auto *object = parsed.getDynamicObject();
    REQUIRE(object != nullptr);

    const auto asJuceString = [](const std::string &value) {
        return juce::String::fromUTF8(value.data(), static_cast<int>(value.size()));
    };
    CHECK(object->getProperty("run_id").toString() == asJuceString(report.runId));
    CHECK(object->getProperty("session_id").toString() == asJuceString(report.sessionId));
    CHECK(object->getProperty("export_id").toString() == asJuceString(report.exportId));
    CHECK(object->getProperty("terminal_state").toString() == asJuceString(report.terminalState));
    CHECK(object->getProperty("determinism_verified") == juce::var(true));

    const auto *stages = object->getProperty("stage_timings").getArray();
    REQUIRE(stages != nullptr);
    REQUIRE(stages->size() == 1);
    const auto *stage = (*stages)[0].getDynamicObject();
    REQUIRE(stage != nullptr);
    CHECK(stage->getProperty("stage").toString() == asJuceString(report.stageTimings.front().stageName));
    CHECK(static_cast<double>(stage->getProperty("elapsed_ms")) == 1.25);

    const auto *warnings = object->getProperty("warnings").getArray();
    REQUIRE(warnings != nullptr);
    REQUIRE(warnings->size() == 1);
    CHECK((*warnings)[0].toString() == asJuceString(report.warnings.front()));
    CHECK(json.find("\\u0001") != std::string::npos);

    const auto rejectedRoot = root / L"rejected";
    std::filesystem::create_directories(rejectedRoot);
    const auto outputPath = rejectedRoot / L"pipeline_report.json";
    const std::string invalidUtf8("\xC3\x28", 2);
    const auto checkRejected = [&](const david303ttl::wfcTTL::io::ReportData &rejected,
                                   const std::string_view fieldName) {
        const auto result = writer.write(rejectedRoot, rejected);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == david303ttl::wfcTTL::core::ErrorCode::InvalidArgument);
        CHECK(std::string_view(result.error().message).find(fieldName) != std::string_view::npos);
        CHECK(std::string_view(result.error().message).find("UTF-8") != std::string_view::npos);
        CHECK_FALSE(std::filesystem::exists(outputPath));
    };

    using Report = david303ttl::wfcTTL::io::ReportData;
    const std::pair<void (*)(Report &, const std::string &), const char *> invalidFields[] = {
        {[](Report &report, const std::string &value) { report.runId = value; }, "run_id"},
        {[](Report &report, const std::string &value) { report.sessionId = value; }, "session_id"},
        {[](Report &report, const std::string &value) { report.exportId = value; }, "export_id"},
        {[](Report &report, const std::string &value) { report.terminalState = value; }, "terminal_state"},
        {[](Report &report, const std::string &value) { report.stageTimings.push_back({value, 1.0}); }, "stage name"},
        {[](Report &report, const std::string &value) { report.warnings.push_back(value); }, "warning"}};
    for (const auto &[assign, fieldName] : invalidFields)
    {
        Report invalid;
        assign(invalid, invalidUtf8);
        checkRejected(invalid, fieldName);
    }

    const std::array<double, 3> nonFiniteValues{
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};

    for (const auto value : nonFiniteValues)
    {
        CAPTURE(value);
        david303ttl::wfcTTL::io::ReportData nonFinite;
        nonFinite.stageTimings.push_back({"analyze", value});
        const auto result = writer.write(rejectedRoot, nonFinite);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == david303ttl::wfcTTL::core::ErrorCode::InvalidArgument);
        CHECK(std::string_view(result.error().message).find("elapsed_ms") != std::string_view::npos);
        CHECK_FALSE(std::filesystem::exists(outputPath));
    }
}

}
