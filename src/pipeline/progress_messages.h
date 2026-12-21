// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_PROGRESS_MESSAGES_H
#define DAVID303TTL_WFCTTL_PIPELINE_PROGRESS_MESSAGES_H

#include <cstdint>
#include <string_view>

namespace david303ttl::wfcTTL::pipeline::progress_messages {

enum class MessageKey : uint8_t
{
    DecodeStarted,
    DecodeCompleted,
    AnalyzeStarted,
    AnalyzeCompleted,
    SelectionStarted,
    SelectionCompleted,
    ExportStagingStarted,
    ExportCommitStarted,
    ExportCommitted,
    SaveCyclesStarted,
    SaveCyclesCommitted,
    StageFailed
};

[[nodiscard]] std::string_view text(MessageKey key) noexcept;

}

#endif
