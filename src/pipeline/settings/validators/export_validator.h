// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_EXPORT_VALIDATOR_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_EXPORT_VALIDATOR_H

#include "pipeline/settings_validator.h"

namespace david303ttl::wfcTTL::pipeline::settings::validators {

class ExportValidator
{
public:
    [[nodiscard]] ValidationResult validate(const ui::ExportSettings& settings) const noexcept;
    [[nodiscard]] bool clampToValid(ui::ExportSettings& settings, LoadDiagnostics& diagnostics) const;
};

}

#endif
