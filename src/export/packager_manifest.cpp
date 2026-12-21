// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "export/packager_internal.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/constants.h"
#include "core/enum_mapping.h"
#include "core/json.h"
#include "core/storage_utils.h"

namespace david303ttl::wfcTTL::exporting {

namespace {

namespace json = core::json;
using core::enum_mapping::StringStyle;

constexpr size_t kNoPhaseAlignmentOffset = 0U;

[[nodiscard]] juce::var cycleProvenance(const CycleInput &cycle)
{
    auto object = json::makeObject();
    if (!cycle.libraryKey.empty())
    {
        json::set(object, "library_key", json::text(cycle.libraryKey));
    }
    json::set(object, "cycle_id", cycle.cycleId);
    json::set(object, "source_file", json::text(core::storage::pathToUtf8(cycle.sourceFile)));
    json::set(object, "source_start_sample", static_cast<juce::int64>(cycle.sourceStartSample));
    json::set(object, "source_end_sample", static_cast<juce::int64>(cycle.sourceEndSample));
    return object;
}

[[nodiscard]] juce::var portablePath(const std::filesystem::path &path)
{
    return json::text(core::storage::pathToPortableUtf8(path));
}

}

[[nodiscard]] PreparationStats aggregatePreparationStats(const std::vector<PreparedFrame> &frames)
{
    PreparationStats stats;
    stats.totalFrames = frames.size();
    for (const auto &frame : frames)
    {
        if (frame.preparationReport.dcRemoved)
        {
            ++stats.framesWithDcRemoved;
        }
        if (frame.preparationReport.phaseAlignmentOffset > kNoPhaseAlignmentOffset)
        {
            ++stats.framesWithPhaseAligned;
        }
        if (frame.preparationReport.usedFallbackResampler)
        {
            ++stats.framesWithFallbackResampler;
        }
        stats.totalInputLength += frame.preparationReport.inputLength;
        stats.totalOutputLength += frame.preparationReport.outputLength;
    }
    return stats;
}

[[nodiscard]] std::string buildExportJson(const PackagingConfig &config, const ExportManifestInputs &inputs)
{
    const auto &prepStats = inputs.prepStats;
    const auto &cycles = *inputs.selectedCycles;
    const auto &chains = *inputs.chains;

    auto normalization = json::makeObject();
    json::set(normalization, "peak_target_dbfs", json::number(config.normalizationPolicy.peakTargetDbfs));
    json::set(normalization, "allow_clipping", config.normalizationPolicy.allowClipping);

    auto preparation = json::makeObject();
    json::set(preparation, "total_frames", static_cast<juce::int64>(prepStats.totalFrames));
    json::set(preparation, "frames_with_dc_removed", static_cast<juce::int64>(prepStats.framesWithDcRemoved));
    json::set(preparation, "frames_with_phase_aligned", static_cast<juce::int64>(prepStats.framesWithPhaseAligned));
    json::set(preparation, "frames_with_fallback_resampler",
              static_cast<juce::int64>(prepStats.framesWithFallbackResampler));
    json::set(preparation, "total_input_samples", static_cast<juce::int64>(prepStats.totalInputLength));
    json::set(preparation, "total_output_samples", static_cast<juce::int64>(prepStats.totalOutputLength));

    std::vector<juce::var> chainItems;
    for (size_t written = 0; written < chains.chainRelativePaths.size(); ++written)
    {
        const auto firstCycle = chains.chainIndices[written] * static_cast<size_t>(config.targetCount);
        std::vector<juce::var> chainCycles;
        for (int frame = 0; frame < config.targetCount; ++frame)
        {
            chainCycles.push_back(cycleProvenance(cycles[firstCycle + static_cast<size_t>(frame)]));
        }
        auto chain = json::makeObject();
        json::set(chain, "file", portablePath(chains.chainRelativePaths[written]));
        json::set(chain, "cycles", json::array(std::move(chainCycles)));
        chainItems.push_back(std::move(chain));
    }

    auto root = json::makeObject();
    json::set(root, "export_id", json::text(inputs.resolvedExportId));
    if (config.workingRegion.has_value())
    {
        auto region = *config.workingRegion;
        region.validateAndApplyDefaults();
        json::set(root, "working_region", region.toVar());
    }
    json::set(root, "frame_count", config.targetCount);
    json::set(root, "chain_multiplier", config.chainMultiplier);
    json::set(root, "frame_length", config.frameLength);
    json::set(root, "tuning", json::text(tuningName(config.frameLength)));
    json::set(root, "sample_rate", config.sampleRate);
    json::set(root, "bit_depth", core::constants::kExportBitDepth);
    json::set(root, "dither_mode", json::text(core::enum_mapping::toString(config.ditherMode, StringStyle::SnapshotSnakeCase)));
    json::set(root, "resampler_policy",
              json::text(core::enum_mapping::toString(config.resamplerPolicy, StringStyle::SnapshotSnakeCase)));
    json::set(root, "normalization", normalization);
    json::set(root, "preparation_report", preparation);
    json::set(root, "chains", json::array(std::move(chainItems)));

    if (inputs.targetLengthCycles != nullptr)
    {
        const auto &targets = *inputs.targetLengthCycles;
        std::vector<juce::var> targetItems;
        for (size_t written = 0; written < targets.relativePaths.size(); ++written)
        {
            auto item = json::makeObject();
            json::set(item, "file", portablePath(targets.relativePaths[written]));
            json::set(item, "cycle", cycleProvenance(cycles[targets.cycleIndices[written]]));
            targetItems.push_back(std::move(item));
        }
        json::set(root, "target_length_cycles", json::array(std::move(targetItems)));
    }
    return json::writeDocument(root);
}

}
