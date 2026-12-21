// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_ID_GENERATOR_H
#define DAVID303TTL_WFCTTL_CORE_ID_GENERATOR_H

#include <cstdint>
#include <string>

namespace david303ttl::wfcTTL::core {

struct IdGeneratorState
{
    uint64_t lastTimestampMs{0};
    uint32_t logicalCounter{0};
};

class IdGenerator
{
  public:
    [[nodiscard]] std::string nextSessionId();
    [[nodiscard]] std::string nextExportId();
    void advanceTime(uint64_t nowMs) noexcept;
    [[nodiscard]] IdGeneratorState state() const noexcept { return state_; }

  private:
    [[nodiscard]] std::string next(const char *prefix);
    [[nodiscard]] static uint64_t nowMs() noexcept;

    IdGeneratorState state_{};
};

}

#endif
