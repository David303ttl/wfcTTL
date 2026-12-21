// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_SELECTION_VALIDATOR_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_SELECTION_VALIDATOR_H

#include "pipeline/settings_validator.h"

namespace david303ttl::wfcTTL::pipeline::settings::validators {

class SelectionValidator
{
public:
    [[nodiscard]] ValidationResult validate(const ui::SelectionSettings& settings) const noexcept;
    [[nodiscard]] bool clampToValid(ui::SelectionSettings& settings, LoadDiagnostics& diagnostics) const;
};

}

#endif
