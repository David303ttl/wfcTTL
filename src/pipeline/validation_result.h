// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_VALIDATION_RESULT_H
#define DAVID303TTL_WFCTTL_PIPELINE_VALIDATION_RESULT_H

#include <string>
#include <unordered_map>
#include <vector>

namespace david303ttl::wfcTTL::pipeline {

struct ValidationResult
{
    bool isValid{true};
    bool canRun{true};

    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    std::vector<std::string> info;
    std::unordered_map<std::string, std::string> fieldErrors;

    void addError(const std::string& field, const std::string& message);
    void addWarning(const std::string& field, const std::string& message);
    void addInfo(const std::string& field, const std::string& message);
    void merge(const ValidationResult& other);

    [[nodiscard]] bool hasIssues() const noexcept;
    [[nodiscard]] std::string summary() const;
};

}

#endif
