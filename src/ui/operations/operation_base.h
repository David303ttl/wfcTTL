// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_BASE_H
#define DAVID303TTL_WFCTTL_UI_OPERATIONS_OPERATION_BASE_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace david303ttl::wfcTTL::ui {

struct RuntimeSettingsSnapshot;
class WorkflowModel;

}

namespace david303ttl::wfcTTL::ui::operations {

using WorkerProgressCallback =
    std::function<void(uint64_t runToken, std::string stage, float progress, std::string_view message, double elapsedMs)>;

class IOperation
{
  public:
    virtual ~IOperation() = default;
    virtual void start() = 0;
    virtual void requestCancel() = 0;

    [[nodiscard]] virtual bool canExecute(
        const RuntimeSettingsSnapshot& settings,
        const WorkflowModel* workflow) const = 0;
};

class OperationBase : public IOperation
{
  public:
    void requestCancel() override;

  protected:
    [[nodiscard]] bool beginRun();
    [[nodiscard]] bool isCancellationRequested() const;

  private:
    std::atomic_bool started_{false};
    std::atomic<bool> cancelRequested_{false};
};

}

#endif
