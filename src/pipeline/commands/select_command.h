// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_SELECT_COMMAND_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_SELECT_COMMAND_H

#include "pipeline/command.h"
#include "selection/selector.h"

namespace david303ttl::wfcTTL::pipeline {

class SelectCommand : public Command
{
  public:
    core::Result<CommandResult> execute(CommandContext &context) override;
    [[nodiscard]] ValidationResult validate(const CommandContext &context) const override;
    [[nodiscard]] std::string_view name() const noexcept override { return "select"; }
    [[nodiscard]] float progressWeight() const noexcept override;

  private:
    selection::Selector selector_;
};

}

#endif
