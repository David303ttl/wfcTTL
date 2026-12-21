// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/error.h"
#include "core/storage_utils.h"

namespace core = david303ttl::wfcTTL::core;
namespace storage = david303ttl::wfcTTL::core::storage;

namespace {

void requireRoundTrip(const std::filesystem::path &original)
{
    const std::string utf8 = storage::pathToUtf8(original);
    const std::filesystem::path decoded = storage::pathFromUtf8(utf8);
    REQUIRE((decoded == original));
    REQUIRE(storage::pathToUtf8(decoded) == utf8);
}

}

TEST_CASE("Storage paths round-trip UTF-8 and portable separators",
          "[core][storage]")
{
    REQUIRE(storage::pathToUtf8({}).empty());
    REQUIRE(storage::pathFromUtf8("").empty());
    requireRoundTrip(std::filesystem::path(L"Users\\ascii_user\\audio\\sample.wav"));
    requireRoundTrip(std::filesystem::path(L"Users\\Pawe\u0142\\za\u017c\u00f3\u0142\u0107_g\u0119\u015bl\u0105_ja\u017a\u0144.wav"));
    requireRoundTrip(std::filesystem::path(L"Audio\\\u00c4\u00d6\u00dc\u00e4\u00f6\u00fc\u00df_klang.wav"));
    requireRoundTrip(std::filesystem::path(L"Audio\\\u043f\u0440\u0438\u0432\u0435\u0442_\u043c\u0438\u0440.wav"));
    requireRoundTrip(std::filesystem::path(L"Audio\\\u65e5\u672c\u8a9e_\u4e2d\u6587.wav"));
    requireRoundTrip(std::filesystem::path(L"Audio\\\U0001F3B5\U0001F3B9_wave.wav"));
    requireRoundTrip(std::filesystem::path(
        L"Users\\za\u017c\u00f3\u0142\u0107_\u00df_\u043f\u0440\u0438\u0432\u0435\u0442_\u65e5\u672c\\\U0001F3B5_source.wav"));

    const std::filesystem::path original(L"Users\\Pawe\u0142\\\u65e5\u672c\\wave.wav");
    const std::string padded = storage::pathToUtf8(original) + "_trailing";
    const std::string_view slice(padded.data(), padded.size() - std::char_traits<char>::length("_trailing"));
    REQUIRE((storage::pathFromUtf8(slice) == original));
    const std::string portable = storage::pathToPortableUtf8(original);
    REQUIRE(portable.find('\\') == std::string::npos);
    REQUIRE((storage::pathFromUtf8(portable).lexically_normal() == original.lexically_normal()));

}

TEST_CASE("Storage writes and locks", "[core][storage]")
{
    SECTION("Concurrent atomic writes leave one complete document and no temporary files")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("atomic_storage_writes");
        const auto documentPath = root / "settings.json";
        constexpr int kWriterCount = 8;
        constexpr int kWritesPerWriter = 8;
        std::atomic<bool> allWritesSucceeded{true};
        std::vector<std::string> documents;
        documents.reserve(kWriterCount);
        for (int writer = 0; writer < kWriterCount; ++writer)
        {
            documents.push_back("{\"writer\":" + std::to_string(writer) + ",\"payload\":\"complete\"}\n");
        }

        std::vector<std::thread> writers;
        writers.reserve(kWriterCount);
        for (int writer = 0; writer < kWriterCount; ++writer)
        {
            writers.emplace_back([&, writer]() {
                for (int attempt = 0; attempt < kWritesPerWriter; ++attempt)
                {
                    if (!storage::writeUtf8Atomically(documentPath, documents[static_cast<size_t>(writer)],
                                                      core::ErrorCode::StorageCommitFailed))
                    {
                        allWritesSucceeded.store(false, std::memory_order_relaxed);
                    }
                }
            });
        }
        for (auto &writer : writers)
        {
            writer.join();
        }

        REQUIRE(allWritesSucceeded.load(std::memory_order_relaxed));
        const auto contents = storage::readUtf8Text(documentPath, core::ErrorCode::StorageCommitFailed);
        REQUIRE(contents);
        REQUIRE(std::find(documents.begin(), documents.end(), contents.value()) != documents.end());

        int fileCount = 0;
        for (const auto &entry : std::filesystem::directory_iterator(root))
        {
            static_cast<void>(entry);
            ++fileCount;
        }
        REQUIRE(fileCount == 1);
    }

    SECTION("Exclusive file lock blocks another writer and releases on scope exit")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("storage_lock");
        const auto path = root / ".wfc_lock";
        {
            auto first = storage::ExclusiveFileLock::acquire(path, core::ErrorCode::StorageCommitFailed);
            REQUIRE(first);
            auto second = storage::ExclusiveFileLock::acquire(path, core::ErrorCode::StorageCommitFailed);
            REQUIRE_FALSE(second);
        }

        REQUIRE_FALSE(std::filesystem::exists(path));
        const auto afterRelease = storage::ExclusiveFileLock::acquire(path, core::ErrorCode::StorageCommitFailed);
        REQUIRE(afterRelease);
    }

    SECTION("Collision resolution fails instead of returning an occupied ID")
    {
        const auto root = wfcttl::tests::uniqueTempRoot("storage_id_collisions");
        const std::string base = "group";
        std::ofstream(root / base).put('x');
        for (int suffix = 1; suffix <= 99; ++suffix)
        {
            if (suffix == 50)
            {
                continue;
            }
            std::ofstream(root / storage::appendCollisionSuffix(base, suffix)).put('x');
        }

        const auto available = storage::resolveCollisionId(root, base);
        REQUIRE(available);
        REQUIRE(available.value() == storage::appendCollisionSuffix(base, 50));
        std::ofstream(root / available.value()).put('x');
        const auto exhausted = storage::resolveCollisionId(root, base);
        REQUIRE_FALSE(exhausted);
        REQUIRE(exhausted.error().code == core::ErrorCode::StorageCommitFailed);
    }
}
