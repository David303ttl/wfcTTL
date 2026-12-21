// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <cstdlib>
#include <filesystem>
#include <regex>
#include <string>
#include <thread>
#include <vector>

#include "core/diagnostic_log.h"
#include "core/storage_utils.h"
#include "diagnostic_log_test_utils.h"
#include "test_utils.h"

namespace diagnostics = david303ttl::wfcTTL::core::diagnostics;
namespace storage = david303ttl::wfcTTL::core::storage;

namespace {

constexpr int kWriterThreads = 4;
constexpr int kLinesPerThread = 10;

class ScopedUserProfile
{
  public:
    explicit ScopedUserProfile(const wchar_t *value)
    {
        if (const auto *current = _wgetenv(L"USERPROFILE"))
        {
            previous_ = current;
        }
        REQUIRE(_wputenv_s(L"USERPROFILE", value) == 0);
    }
    ~ScopedUserProfile() { _wputenv_s(L"USERPROFILE", previous_.c_str()); }
    ScopedUserProfile(const ScopedUserProfile &) = delete;
    ScopedUserProfile &operator=(const ScopedUserProfile &) = delete;

  private:
    std::wstring previous_;
};

}

TEST_CASE("Diagnostic log", "[core][log][unicode]")
{
    const auto dataRoot = wfcttl::tests::uniqueTempRoot("diagnostic_log");
    const std::regex linePattern(R"(^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3} (INFO|WARN|ERROR) (\S+) (.*)$)");
    {
        const ScopedUserProfile profile(L"Users\\Jan Kowalski");
        const wfcttl::tests::ScopedLogTarget scope(dataRoot);

        diagnostics::write(diagnostics::Level::Info, "operation", "name=analyze outcome=ok");
        diagnostics::write(diagnostics::Level::Warning, "preview", "first\r\nsecond");
        diagnostics::write(diagnostics::Level::Error, "settings",
                           "cannot open users\\jan kowalski\\Documents\\wfcTTL\\settings.json");

        auto lines = wfcttl::tests::readLogLines(dataRoot);
        REQUIRE(lines.size() == 3);
        std::smatch match;
        REQUIRE(std::regex_match(lines[0], match, linePattern));
        REQUIRE(match[1] == "INFO");
        REQUIRE(match[2] == "operation");
        REQUIRE(match[3] == "name=analyze outcome=ok");
        REQUIRE(std::regex_match(lines[1], match, linePattern));
        REQUIRE(match[1] == "WARN");
        REQUIRE(match[3] == "first  second");
        REQUIRE(std::regex_match(lines[2], match, linePattern));
        REQUIRE(match[1] == "ERROR");
        REQUIRE(lines[2].find("Kowalski") == std::string::npos);
        REQUIRE(lines[2].find("kowalski") == std::string::npos);
        REQUIRE(lines[2].ends_with("cannot open %USERPROFILE%\\Documents\\wfcTTL\\settings.json"));

        std::vector<std::thread> writers;
        for (int thread = 0; thread < kWriterThreads; ++thread)
        {
            writers.emplace_back([thread]() {
                for (int line = 0; line < kLinesPerThread; ++line)
                {
                    diagnostics::write(diagnostics::Level::Info, "operation",
                                       "writer=" + std::to_string(thread) + " line=" + std::to_string(line));
                }
            });
        }
        for (auto &writer : writers)
        {
            writer.join();
        }
        lines = wfcttl::tests::readLogLines(dataRoot);
        REQUIRE(lines.size() == 3U + static_cast<size_t>(kWriterThreads * kLinesPerThread));
        const std::regex writerPattern(R"(^\S+ INFO operation writer=\d+ line=\d+$)");
        for (size_t index = 3; index < lines.size(); ++index)
        {
            REQUIRE(std::regex_match(lines[index], writerPattern));
        }

        const auto active = diagnostics::logFilePath(dataRoot);
        auto backup = active;
        backup += L".1";
        diagnostics::write(diagnostics::Level::Info, "operation",
                           std::string(static_cast<std::size_t>(diagnostics::kMaxFileBytes), 'x'));
        REQUIRE(std::filesystem::file_size(active) > diagnostics::kMaxFileBytes);
        REQUIRE_FALSE(std::filesystem::exists(backup));
        diagnostics::write(diagnostics::Level::Info, "operation", "after rotation");
        REQUIRE(std::filesystem::exists(backup));
        REQUIRE(std::filesystem::file_size(backup) > diagnostics::kMaxFileBytes);
        lines = wfcttl::tests::readLogLines(dataRoot);
        REQUIRE(lines.size() == 1);
        REQUIRE(lines.front().ends_with("after rotation"));
    }

    const auto detachedRoot = wfcttl::tests::uniqueTempRoot("diagnostic_log_detached");
    diagnostics::open(detachedRoot);
    diagnostics::open({});
    REQUIRE_NOTHROW(diagnostics::write(diagnostics::Level::Info, "operation", "no target"));
    REQUIRE_FALSE(std::filesystem::exists(diagnostics::logFilePath(detachedRoot)));

    REQUIRE(diagnostics::pathLabel(std::filesystem::path(L"Users\\someone\\Music\\sample.wav")) == "sample.wav");
    REQUIRE(diagnostics::pathLabel(std::filesystem::path(L"\u017ar\u00f3d\u0142a\\d\u017awi\u0119k.wav")) ==
            storage::pathToUtf8(std::filesystem::path(L"d\u017awi\u0119k.wav")));
    REQUIRE(diagnostics::pathLabel({}).empty());
}
