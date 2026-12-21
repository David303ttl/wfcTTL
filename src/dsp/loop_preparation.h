// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_LOOP_PREPARATION_H
#define DAVID303TTL_WFCTTL_DSP_LOOP_PREPARATION_H

#include <cstddef>
#include <span>
#include <vector>

#include "core/constants.h"
#include "core/result.h"
#include "export/packager.h"

namespace david303ttl::wfcTTL::dsp {

struct LoopPreparationConfig
{

    int sourceSampleRate{core::constants::kDefaultSampleRate};

    int targetSampleRate{core::constants::kDefaultSampleRate};

    int targetFrameLength{core::constants::kDigitaktFrameLenC3};

    bool phaseAlign{true};

    bool removeDc{true};

    exporting::ResamplerPolicy resamplerPolicy{exporting::ResamplerPolicy::HighQualityBandlimited};
};

struct LoopPreparationReport
{

    bool usedFallbackResampler{false};

    size_t phaseAlignmentOffset{0};

    bool dcRemoved{false};

    size_t inputLength{0};

    size_t outputLength{0};
};

[[nodiscard]] core::Result<std::vector<float>>
prepareLoopForPlaybackOrExport(
    std::span<const float> input,
    const LoopPreparationConfig& config,
    LoopPreparationReport* report = nullptr);

[[nodiscard]] core::Result<void>
validateLoopPreparationConfig(const LoopPreparationConfig& config);

}

#endif
