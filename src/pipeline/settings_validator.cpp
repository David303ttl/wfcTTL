// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings_validator.h"

#include <sstream>

#include "core/validation_utils.h"
#include "pipeline/settings/validators/detection_validator.h"
#include "pipeline/settings/validators/export_validator.h"
#include "pipeline/settings/validators/selection_validator.h"

namespace david303ttl::wfcTTL::pipeline {

void ValidationResult::addError(const std::string& field, const std::string& message)
{
    isValid = false;
    errors.push_back(core::formatValidationMessage(field, message));
    fieldErrors[field] = message;
}

void ValidationResult::addWarning(const std::string& field, const std::string& message)
{
    warnings.push_back(core::formatValidationMessage(field, message));
}

void ValidationResult::addInfo(const std::string& field, const std::string& message)
{
    info.push_back(core::formatValidationMessage(field, message));
}

void ValidationResult::merge(const ValidationResult& other)
{
    if (!other.isValid)
    {
        isValid = false;
    }
    if (!other.canRun)
    {
        canRun = false;
    }

    core::mergeValidationContainers(errors, other.errors);
    core::mergeValidationContainers(warnings, other.warnings);
    core::mergeValidationContainers(info, other.info);
    core::mergeValidationContainers(fieldErrors, other.fieldErrors);
}

bool ValidationResult::hasIssues() const noexcept
{
    return !errors.empty() || !warnings.empty();
}

std::string ValidationResult::summary() const
{
    std::ostringstream oss;
    if (!errors.empty())
    {
        oss << "Errors (" << errors.size() << "):\n";
        for (const auto& error : errors)
        {
            oss << "  - " << error << "\n";
        }
    }
    if (!warnings.empty())
    {
        oss << "Warnings (" << warnings.size() << "):\n";
        for (const auto& warning : warnings)
        {
            oss << "  - " << warning << "\n";
        }
    }
    if (!info.empty())
    {
        oss << "Info (" << info.size() << "):\n";
        for (const auto& infoMsg : info)
        {
            oss << "  - " << infoMsg << "\n";
        }
    }
    if (isValid && canRun && errors.empty() && warnings.empty())
    {
        oss << "All settings valid.";
    }
    return oss.str();
}

ValidationResult validateDetection(const ui::DetectionSettings& settings) noexcept
{
    return settings::validators::DetectionValidator{}.validate(settings);
}

ValidationResult validateSelection(const ui::SelectionSettings& settings) noexcept
{
    return settings::validators::SelectionValidator{}.validate(settings);
}

ValidationResult validateExport(const ui::ExportSettings& settings) noexcept
{
    return settings::validators::ExportValidator{}.validate(settings);
}

ValidationResult validate(const Settings& settings) noexcept
{
    ValidationResult result;
    result.merge(validateDetection(settings.detection));
    result.merge(validateSelection(settings.selection));
    result.merge(validateExport(settings.exportSettings));
    return result;
}

}
