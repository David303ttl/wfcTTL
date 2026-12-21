// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/normalization_policy.h"

#include <algorithm>
#include <cmath>

#include "core/constants.h"
#include "core/error.h"
#include "dsp/loop_conditioning.h"

namespace david303ttl::wfcTTL::exporting {

core::Result<void> validateNormalizationPolicy(const NormalizationPolicy &policy)
{
    if (!std::isfinite(policy.peakTargetDbfs) ||
        policy.peakTargetDbfs < core::constants::kNormalizationPeakTargetDbfsMin ||
        policy.peakTargetDbfs > core::constants::kNormalizationPeakTargetDbfsMax)
    {
        return core::makeError(core::ErrorCode::ExportWriteFailed);
    }
    return {};
}

void applyNormalizationPolicyInPlace(std::vector<float> &samples, const NormalizationPolicy &policy)
{
    if (samples.empty())
    {
        return;
    }

    dsp::normalizePeakInPlace(samples);
    const auto targetLinear = std::pow(10.0f, policy.peakTargetDbfs / core::constants::kNormalizationDbToLinearFactor);
    for (auto &sample : samples)
    {
        sample *= targetLinear;
    }

    if (policy.allowClipping)
    {
        return;
    }

    float peak = 0.0f;
    for (const auto sample : samples)
    {
        peak = std::max(peak, std::abs(sample));
    }

    if (peak <= 1.0f + core::constants::kNormalizationSilenceThreshold)
    {
        return;
    }

    const auto scale = 1.0f / peak;
    for (auto &sample : samples)
    {
        sample *= scale;
    }
}

}
