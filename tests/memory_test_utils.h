// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef WFCTTL_TESTS_MEMORY_TEST_UTILS_H
#define WFCTTL_TESTS_MEMORY_TEST_UTILS_H

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

namespace wfcttl::tests {

inline constexpr double kBytesPerKilobyte = 1024.0;
inline constexpr double kBytesPerMegabyte = kBytesPerKilobyte * kBytesPerKilobyte;

enum class ProcessMemoryMetric
{
    WorkingSet,
    PeakWorkingSet
};

[[nodiscard]] inline double readProcessMemoryMb(const ProcessMemoryMetric metric) noexcept
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters)) == 0)
    {
        return 0.0;
    }
    const auto bytes = metric == ProcessMemoryMetric::PeakWorkingSet ? counters.PeakWorkingSetSize
                                                                   : counters.WorkingSetSize;
    return static_cast<double>(bytes) / kBytesPerMegabyte;
#else
    (void)metric;
    return 0.0;
#endif
}

[[nodiscard]] inline double readWorkingSetMb() noexcept
{
    return readProcessMemoryMb(ProcessMemoryMetric::WorkingSet);
}

[[nodiscard]] inline double readPeakWorkingSetMb() noexcept
{
    return readProcessMemoryMb(ProcessMemoryMetric::PeakWorkingSet);
}

}

#endif
