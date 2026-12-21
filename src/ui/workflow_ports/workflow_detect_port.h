// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_WORKFLOW_DETECT_PORT_H
#define DAVID303TTL_WFCTTL_UI_WORKFLOW_DETECT_PORT_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui {

class IWorkflowDetectPort
{
  public:
    virtual ~IWorkflowDetectPort() = default;

    [[nodiscard]] virtual bool hasDetectionResults() const noexcept = 0;
    [[nodiscard]] virtual const std::vector<std::string> &availableCycleIds() const noexcept = 0;
    [[nodiscard]] virtual int focusedCycleId() const noexcept = 0;
    virtual void setFocusedCycleId(int cycleId) noexcept = 0;

    [[nodiscard]] virtual bool hasCycleCorrections() const noexcept = 0;
    [[nodiscard]] virtual std::vector<DetectedCycleCandidate> getCycleCorrections() const = 0;
    [[nodiscard]] virtual std::optional<std::pair<int, int>>
    effectiveCycleSpan(const std::string &cycleId) const = 0;
    virtual void resetCycleCorrections() = 0;

    [[nodiscard]] virtual bool removeCycles(const std::vector<int> &indices) = 0;
    [[nodiscard]] virtual bool editCycleBoundaries(const std::string &cycleId,
                                                   int newStart,
                                                   int newEnd,
                                                   bool recordHistory = true) = 0;
    [[nodiscard]] virtual std::vector<int> getCycleBoundaries(int cycleIndex) const = 0;
    [[nodiscard]] virtual std::string getCycleId(int cycleIndex) const = 0;

    [[nodiscard]] virtual CycleCuration getCycleCuration(const std::string &cycleId) const = 0;
    virtual void setCycleQuality(const std::vector<std::string> &cycleIds, bool isGood) = 0;
    virtual void setCycleNotes(const std::string &cycleId, std::string notes) = 0;
};

}

#endif
