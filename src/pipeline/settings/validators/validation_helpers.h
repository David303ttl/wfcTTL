// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_VALIDATION_HELPERS_H
#define DAVID303TTL_WFCTTL_PIPELINE_SETTINGS_VALIDATORS_VALIDATION_HELPERS_H

#include <cmath>
#include <sstream>
#include <string>
#include <type_traits>

#include "pipeline/settings.h"
#include "pipeline/validation_result.h"

namespace david303ttl::wfcTTL::pipeline::settings::validators::detail
{

template <typename TValue> [[nodiscard]] std::string formatValue(const TValue value)
{
    std::ostringstream stream;
    stream << value;
    return stream.str();
}

template <typename TValue> [[nodiscard]] bool isFiniteValue(const TValue value)
{
    if constexpr (std::is_floating_point_v<TValue>)
    {
        return std::isfinite(value);
    }
    else
    {
        return true;
    }
}

template <typename TValue>
void requireInBounds(ValidationResult &result, const char *fieldName, const TValue value,
                     const TValue minValue, const TValue maxValue)
{
    if (!isFiniteValue(value))
    {
        result.addError(fieldName, "Must be a finite number.");
        return;
    }
    if (value < minValue || value > maxValue)
    {
        result.addError(fieldName, "Must be between " + formatValue(minValue) + " and " +
                                       formatValue(maxValue) + ", got " + formatValue(value) + ".");
    }
}

template <typename TValue>
bool clampToBounds(TValue &value, const TValue minValue, const TValue maxValue,
                   LoadDiagnostics &diagnostics, const char *fieldName)
{
    TValue bound = value;
    if (!isFiniteValue(value))
    {
        bound = std::isnan(static_cast<double>(value)) || value < TValue{} ? minValue : maxValue;
    }
    else if (value < minValue)
    {
        bound = minValue;
    }
    else if (value > maxValue)
    {
        bound = maxValue;
    }
    else
    {
        return false;
    }
    diagnostics.addClamped(fieldName,
                           "clamped from " + formatValue(value) + " to " + formatValue(bound));
    value = bound;
    return true;
}

}

#endif
