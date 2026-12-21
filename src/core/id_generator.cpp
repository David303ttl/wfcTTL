// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/id_generator.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <sstream>

namespace david303ttl::wfcTTL::core {

namespace {

constexpr uint32_t kMaxCounter = 0xFFFFU;
constexpr int kCounterWidth = 4;

}

uint64_t IdGenerator::nowMs() noexcept
{
    const auto now = std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
    return static_cast<uint64_t>(now.time_since_epoch().count());
}

void IdGenerator::advanceTime(const uint64_t nowMsValue) noexcept
{
    const auto monotonicNow = std::max(nowMsValue, state_.lastTimestampMs);
    if (monotonicNow > state_.lastTimestampMs)
    {
        state_.lastTimestampMs = monotonicNow;
        state_.logicalCounter = 0;
        return;
    }

    if (state_.logicalCounter < kMaxCounter)
    {
        ++state_.logicalCounter;
        return;
    }

    ++state_.lastTimestampMs;
    state_.logicalCounter = 0;
}

std::string IdGenerator::next(const char *prefix)
{
    advanceTime(nowMs());

    std::ostringstream stream;
    stream << prefix << '_' << state_.lastTimestampMs << '_'
           << std::setw(kCounterWidth) << std::setfill('0') << state_.logicalCounter;
    return stream.str();
}

std::string IdGenerator::nextSessionId()
{
    return next("sess");
}

std::string IdGenerator::nextExportId()
{
    return next("exp");
}

}
