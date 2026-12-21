// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_EXPORT_NORMALIZATION_POLICY_H
#define DAVID303TTL_WFCTTL_EXPORT_NORMALIZATION_POLICY_H

#include <vector>

#include "core/constants.h"
#include "core/result.h"

namespace david303ttl::wfcTTL::exporting {

struct NormalizationPolicy
{
    float peakTargetDbfs{core::constants::kNormalizationPeakTargetDbfs};
    bool allowClipping{core::constants::kNormalizationAllowClipping};
};

[[nodiscard]] core::Result<void> validateNormalizationPolicy(const NormalizationPolicy &policy);
void applyNormalizationPolicyInPlace(std::vector<float> &samples, const NormalizationPolicy &policy);

}

#endif
