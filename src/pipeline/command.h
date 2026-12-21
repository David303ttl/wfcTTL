// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMAND_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMAND_H

#include <string_view>

#include "core/result.h"
#include "pipeline/command_context.h"
#include "pipeline/validation_result.h"

namespace david303ttl::wfcTTL::pipeline {

class Command
{
  public:
    virtual ~Command() = default;

    virtual core::Result<CommandResult> execute(CommandContext &context) = 0;
    [[nodiscard]] virtual ValidationResult validate(const CommandContext &context) const = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual float progressWeight() const noexcept = 0;
};

}

#endif
