// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/settings/validators/export_validator.h"

#include <string>

namespace david303ttl::wfcTTL::pipeline::settings::validators {

ValidationResult ExportValidator::validate(const ui::ExportSettings& settings) const noexcept
{
    ValidationResult result;

    if (core::constants::findExportRate(settings.sampleRate) == nullptr)
    {
        result.addError("sampleRate", "Choose a supported export sample rate.");
    }

    if (!core::constants::isSupportedExportFrameLength(settings.frameLength, settings.sampleRate))
    {
        result.addError("frameLength", "Choose a supported export frame length.");
    }

    return result;
}

bool ExportValidator::clampToValid(ui::ExportSettings& settings, LoadDiagnostics& diagnostics) const
{
    bool changed = false;

    if (core::constants::findExportRate(settings.sampleRate) == nullptr)
    {
        diagnostics.addClamped(
            "exportSettings.sampleRate",
            "unsupported value " + std::to_string(settings.sampleRate) + ", reset to " +
                std::to_string(core::constants::kDefaultSampleRate));
        settings.sampleRate = core::constants::kDefaultSampleRate;
        changed = true;
    }

    if (!core::constants::isSupportedExportFrameLength(settings.frameLength, settings.sampleRate))
    {
        auto defaults = ui::ExportSettings::defaults();
        defaults.setSampleRate(settings.sampleRate);
        const auto defaultLength = defaults.frameLength;
        diagnostics.addClamped(
            "exportSettings.frameLength",
            "unsupported value " + std::to_string(settings.frameLength) + ", reset to " +
                std::to_string(defaultLength));
        settings.frameLength = defaultLength;
        changed = true;
    }

    return changed;
}

}
