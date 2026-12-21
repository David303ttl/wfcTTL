// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_ANALYZE_COMMAND_H
#define DAVID303TTL_WFCTTL_PIPELINE_COMMANDS_ANALYZE_COMMAND_H

#include "detection/detector.h"
#include "pipeline/command.h"
#include "processing/scanner_engine.h"

namespace david303ttl::wfcTTL::pipeline {

class AnalyzeCommand : public Command
{
  public:
    core::Result<CommandResult> execute(CommandContext &context) override;
    [[nodiscard]] ValidationResult validate(const CommandContext &context) const override;
    [[nodiscard]] std::string_view name() const noexcept override { return "analyze"; }
    [[nodiscard]] float progressWeight() const noexcept override;

  private:
    processing::ScannerEngine scanner_;
    detection::Detector detector_;
};

}

#endif
