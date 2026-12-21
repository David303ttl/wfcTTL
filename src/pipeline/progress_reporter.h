// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_PROGRESS_REPORTER_H
#define DAVID303TTL_WFCTTL_PIPELINE_PROGRESS_REPORTER_H

#include <optional>
#include <string_view>

#include "core/error.h"

namespace david303ttl::wfcTTL::pipeline {

class ProgressReporter
{
  public:
    virtual ~ProgressReporter() = default;
    virtual void onStageStarted(std::string_view stageName, float normalizedProgress,
                                std::string_view message) = 0;
    virtual void onProgress(std::string_view stageName, float normalizedProgress,
                            std::string_view message) = 0;
    virtual void onStageCompleted(std::string_view stageName, float normalizedProgress,
                                  std::string_view message, double stageElapsedMs) = 0;
    virtual void onError(std::string_view stageName, core::ErrorCode errorCode,
                         std::string_view message) = 0;
};

}

#endif
