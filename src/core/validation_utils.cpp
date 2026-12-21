// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/validation_utils.h"

namespace david303ttl::wfcTTL::core {

std::string formatValidationMessage(const std::string& field, const std::string& message)
{
    return "[" + field + "] " + message;
}

}
