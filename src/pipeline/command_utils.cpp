// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "pipeline/command_utils.h"

#include <algorithm>

#include "core/constants.h"
#include "core/error.h"
#include "dsp/loop_conditioning.h"

namespace david303ttl::wfcTTL::pipeline {

core::Result<std::vector<selection::Candidate>> makeSelectionCandidates(
    const detection::DetectionResult &detectionResult, const std::span<const float> mono,
    const std::function<bool()> &cancelRequested)
{
    if (cancelRequested && cancelRequested())
    {
        return core::makeError(core::ErrorCode::OperationCancelled);
    }

    std::vector<selection::Candidate> candidates;
    candidates.reserve(detectionResult.featureMatrix.size());

    for (size_t index = 0; index < detectionResult.featureMatrix.size(); ++index)
    {
        if (cancelRequested && cancelRequested())
        {
            return core::makeError(core::ErrorCode::OperationCancelled);
        }

        const auto &feature = detectionResult.featureMatrix[index];
        selection::Candidate candidate;
        candidate.originalIndex = static_cast<int>(index);
        candidate.spectralCentroidHz = feature.spectralCentroidHz;
        candidate.f0Hz = feature.estimatedF0Hz;
        candidate.oddEvenRatio = feature.oddEvenRatio;
        candidate.confidence = feature.confidence;
        if (index < detectionResult.cycles.size())
        {
            const auto &cycle = detectionResult.cycles[index];
            const auto start = std::min(static_cast<size_t>(std::max(0, cycle.startSample)), mono.size());
            const auto end = std::clamp(static_cast<size_t>(std::max(0, cycle.endSample)), start, mono.size());
            candidate.samples = mono.subspan(start, end - start);
        }
        candidates.push_back(candidate);
    }

    return candidates;
}

std::vector<exporting::CycleInput> makeExportCycles(const std::span<const float> mono,
                                                    const detection::DetectionResult &detectionResult,
                                                    const selection::Result &selectionResult,
                                                    const std::filesystem::path &sourceFile)
{
    std::vector<exporting::CycleInput> cycles;
    cycles.reserve(selectionResult.selectedIndices.size());
    for (const auto selectedIndex : selectionResult.selectedIndices)
    {
        const auto &detectedCycle = detectionResult.cycles[static_cast<size_t>(selectedIndex)];
        const auto &features = detectionResult.featureMatrix[static_cast<size_t>(selectedIndex)];

        exporting::CycleInput cycle;
        cycle.cycleId = detectedCycle.index + core::constants::kDefaultCycleIdOffset;
        cycle.sourceStartSample = detectedCycle.startSample;
        cycle.sourceEndSample = detectedCycle.endSample;
        cycle.sourceFile = sourceFile;
        cycle.features.spectralCentroidHz = features.spectralCentroidHz;
        cycle.features.f0Hz = features.estimatedF0Hz;
        cycle.features.rms = features.rms;
        cycle.features.spectralFlatness = features.spectralFlatness;
        cycle.features.oddEvenRatio = features.oddEvenRatio;
        cycle.features.spectralRolloffHz = features.spectralRolloffHz;
        cycle.features.spectralBandwidthHz = features.spectralBandwidthHz;

        cycle.samples = dsp::extractLoop(mono, detectedCycle.startSample, detectedCycle.endSample);
        cycles.push_back(std::move(cycle));
    }

    return cycles;
}

}
