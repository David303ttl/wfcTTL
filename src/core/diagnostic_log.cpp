// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/diagnostic_log.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <system_error>

#include <windows.h>

#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::core::diagnostics {

namespace {

constexpr wchar_t kLogDirectoryName[] = L"logs";
constexpr wchar_t kLogFileName[] = L"wfcTTL.log";
constexpr char kProfilePlaceholder[] = "%USERPROFILE%";
constexpr wchar_t kProfileVariable[] = L"USERPROFILE";
constexpr wchar_t kBackupSuffix[] = L".1";
constexpr char kTimeFormat[] = "%Y-%m-%dT%H:%M:%S";
constexpr int kMillisecondDigits = 3;
constexpr int kMillisecondsPerSecond = 1000;

struct Target
{
    std::mutex mutex;
    std::filesystem::path file;
};

Target &target()
{
    static Target instance;
    return instance;
}

[[nodiscard]] const char *levelName(const Level level) noexcept
{
    switch (level)
    {
    case Level::Info:
        return "INFO";
    case Level::Warning:
        return "WARN";
    case Level::Error:
        return "ERROR";
    }
    return "ERROR";
}

[[nodiscard]] std::string timestamp()
{
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % kMillisecondsPerSecond;
    const auto time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &time);
    std::ostringstream stream;
    stream << std::put_time(&local, kTimeFormat) << '.' << std::setw(kMillisecondDigits) << std::setfill('0')
           << milliseconds;
    return stream.str();
}

[[nodiscard]] bool equalsIgnoringAsciiCase(const char left, const char right) noexcept
{
    return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right));
}

[[nodiscard]] std::string scrubProfileDirectory(std::string text)
{
    const auto *profile = _wgetenv(kProfileVariable);
    if (profile == nullptr || profile[0] == L'\0')
    {
        return text;
    }
    const auto needle = storage::pathToUtf8(std::filesystem::path(profile));
    if (needle.empty())
    {
        return text;
    }

    std::string scrubbed;
    scrubbed.reserve(text.size());
    auto cursor = text.cbegin();
    while (cursor != text.cend())
    {
        const auto match = std::search(cursor, text.cend(), needle.cbegin(), needle.cend(), equalsIgnoringAsciiCase);
        scrubbed.append(cursor, match);
        if (match == text.cend())
        {
            break;
        }
        scrubbed.append(kProfilePlaceholder);
        cursor = match + static_cast<std::ptrdiff_t>(needle.size());
    }
    return scrubbed;
}

[[nodiscard]] std::string singleLine(std::string text)
{
    std::replace_if(text.begin(), text.end(), [](const char c) { return c == '\r' || c == '\n'; }, ' ');
    return text;
}

void moveAsideWhenFull(const std::filesystem::path &file)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error || size < kMaxFileBytes)
    {
        return;
    }
    auto backup = file;
    backup += kBackupSuffix;
    std::filesystem::remove(backup, error);
    std::filesystem::rename(file, backup, error);
}

void append(const std::filesystem::path &file, const std::string &line)
{
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error)
    {
        return;
    }
    moveAsideWhenFull(file);
    std::ofstream stream(file, std::ios::binary | std::ios::app);
    if (stream)
    {
        stream << line << '\n';
    }
}

}

std::filesystem::path logFilePath(const std::filesystem::path &dataRoot)
{
    return dataRoot / kLogDirectoryName / kLogFileName;
}

void open(const std::filesystem::path &dataRoot)
{
    auto &state = target();
    const std::scoped_lock lock(state.mutex);
    state.file = dataRoot.empty() ? std::filesystem::path{} : logFilePath(dataRoot);
}

void write(const Level level, const std::string_view component, const std::string_view message)
{
    try
    {
        std::string line = timestamp();
        line += ' ';
        line += levelName(level);
        line += ' ';
        line += component;
        line += ' ';
        line += message;
        line = singleLine(scrubProfileDirectory(std::move(line)));

        ::OutputDebugStringA((line + '\n').c_str());

        auto &state = target();
        const std::scoped_lock lock(state.mutex);
        if (!state.file.empty())
        {
            append(state.file, line);
        }
    }
    catch (...)
    {
    }
}

std::string pathLabel(const std::filesystem::path &path)
{
    return storage::pathToUtf8(path.filename());
}

}
