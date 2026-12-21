// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATOR_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATOR_H

#include <vector>

#include "pipeline/settings.h"
#include "pipeline/validation_result.h"

namespace david303ttl::wfcTTL::pipeline {

[[nodiscard]] ValidationResult validate(const Settings& settings) noexcept;

[[nodiscard]] ValidationResult validateDetection(const ui::DetectionSettings& settings) noexcept;

[[nodiscard]] ValidationResult validateSelection(const ui::SelectionSettings& settings) noexcept;

[[nodiscard]] ValidationResult validateExport(const ui::ExportSettings& settings) noexcept;

}

#endif
