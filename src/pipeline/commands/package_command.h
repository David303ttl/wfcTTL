// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_PACKAGE_COMMAND_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_PACKAGE_COMMAND_H

#include "export/packager.h"
#include "pipeline/command.h"

namespace david303ttl::wfcTTL::pipeline {

class PackageCommand : public Command
{
  public:
    core::Result<CommandResult> execute(CommandContext &context) override;
    [[nodiscard]] ValidationResult validate(const CommandContext &context) const override;
    [[nodiscard]] std::string_view name() const noexcept override { return "export"; }
    [[nodiscard]] float progressWeight() const noexcept override;

  private:
    exporting::Packager packager_;
};

}

#endif
