// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/data_helpers.h"

#include <algorithm>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "core/constants.h"
#include "core/numeric_utils.h"
#include "core/storage_utils.h"
#include "dsp/loop_conditioning.h"
#include "io/audio_file_loader.h"
#include "ui/main-panel.h"
#include "ui/settings_text_codec.h"
#include "ui/workflow_chain_manager.h"

namespace david303ttl::wfcTTL::ui::helpers {

namespace {
constexpr int kFrequencyDisplayPrecision = 1;
constexpr char kUnavailableMetricText[] = "--";

struct LibraryAudioSource
{
    std::shared_ptr<const std::vector<float>> samples;
    int sampleRate{core::constants::kDefaultSampleRate};
    std::filesystem::path sourcePath;
};

std::optional<LibraryAudioSource> resolveFocusedLibraryAudio(MainPanel &panel)
{
    if (!panel.hasLibraryIndexState())
    {
        return std::nullopt;
    }

    const auto *entryPtr =
        pipeline::findLibraryEntry(panel.libraryIndexData(), panel.focusedLibraryStableKeyData());
    if (entryPtr == nullptr)
    {
        return std::nullopt;
    }

    if (entryPtr->cycleId == panel.lastLibraryLoadedCycleIdState() &&
        entryPtr->wavPath == panel.lastLibraryLoadedCyclePathData())
    {
        const auto cachedSamples = panel.lastLibraryLoadedSamplesData();
        if (cachedSamples != nullptr && !cachedSamples->empty())
        {
            return LibraryAudioSource{cachedSamples, panel.lastLibraryLoadedSampleRateState(), entryPtr->wavPath};
        }
    }

    io::AudioFileLoader loader;
    const auto decode = loader.load(entryPtr->wavPath, io::DecodePolicy::libraryCapped());
    if (!decode)
    {
        return std::nullopt;
    }

    const auto &decodedBuffer = decode.value();
    auto mono = decodedBuffer.getMono();
    if (!mono)
    {
        return std::nullopt;
    }

    auto samples = std::make_shared<const std::vector<float>>(std::move(mono.value()));
    if (samples->empty())
    {
        return std::nullopt;
    }

    const auto sampleRate = decodedBuffer.sampleRate();
    const auto sourcePath = entryPtr->wavPath;
    panel.setLastLibraryLoadedCycleId(entryPtr->cycleId);
    panel.setLastLibraryLoadedCyclePath(sourcePath);
    panel.setLastLibraryLoadedSamples(samples);
    panel.setLastLibraryLoadedSampleRate(sampleRate);
    return LibraryAudioSource{std::move(samples), sampleRate, sourcePath};
}

std::optional<app::PreviewRequest> resolveFocusedCyclePreviewRequest(MainPanel &panel)
{
    const auto cache = panel.currentAnalysisCache();
    auto resolveFromAnalysisCache = [&panel, &cache]() -> std::optional<app::PreviewRequest> {
        if (cache == nullptr)
        {
            return std::nullopt;
        }
        const auto cycleId = panel.workflowModel().focusedCycleId();
        if (cycleId < core::constants::kMinValidCycleId)
        {
            return std::nullopt;
        }
        const auto cycleLabel = WorkflowChainManager::makeCycleLabel(cycleId);
        const auto localSpan = panel.workflowModel().effectiveCycleSpan(cycleLabel);
        if (!localSpan.has_value())
        {
            return std::nullopt;
        }

        const auto start = std::max(core::constants::kSampleIndexOrigin, localSpan->first);
        const auto end = std::min(static_cast<int>(cache->overview->samples()->size()), localSpan->second);
        if (start >= end)
        {
            return std::nullopt;
        }

        return app::PreviewRequest{cache->overview->samples(),
                                   static_cast<size_t>(start), static_cast<size_t>(end - start),
                                   cache->input.sampleRate()};
    };
    auto resolveFromLibraryIndex = [&panel]() -> std::optional<app::PreviewRequest> {
        const auto source = resolveFocusedLibraryAudio(panel);
        if (!source.has_value())
        {
            return std::nullopt;
        }
        return app::PreviewRequest{source->samples, 0, source->samples->size(), source->sampleRate};
    };

    if (panel.focusedLibraryStableKeyData().empty())
    {
        return resolveFromAnalysisCache();
    }
    return resolveFromLibraryIndex();
}
}

std::optional<operations::CycleSourceSnapshot> DataHelpers::buildCycleSourceSnapshot(MainPanel &panel)
{
    if (const auto cache = panel.currentAnalysisCache(); cache != nullptr)
    {
        operations::CycleSourceSnapshot snapshot;
        const auto &workflow = panel.workflowModel();
        const auto &availableCycleIds = workflow.availableCycleIds();
        snapshot.items.reserve(availableCycleIds.size());

        std::unordered_map<std::string, size_t> detectionIndexByCycleId;
        const auto detectedCount = std::min({cache->detection.cycles.size(), cache->detection.featureMatrix.size(),
                                              cache->stableCycleIds.size()});
        detectionIndexByCycleId.reserve(detectedCount);
        for (size_t index = 0; index < detectedCount; ++index)
        {
            detectionIndexByCycleId.emplace(cache->stableCycleIds[index], index);
        }

        for (size_t availableIndex = 0; availableIndex < availableCycleIds.size(); ++availableIndex)
        {
            const auto cycleId = parseCycleId(availableCycleIds[availableIndex]);
            if (!cycleId.has_value())
            {
                continue;
            }

            const auto localSpan = workflow.effectiveCycleSpan(availableCycleIds[availableIndex]);
            if (!localSpan.has_value())
            {
                continue;
            }

            const auto start = std::max(core::constants::kCycleBoundaryOrigin, localSpan->first);
            const auto end = std::min(static_cast<int>(cache->overview->samples()->size()), localSpan->second);
            if (start >= end)
            {
                continue;
            }

            const auto sourceOffset = cache->sourceStartSample;
            const auto localStart = static_cast<std::int64_t>(start);
            const auto localEnd = static_cast<std::int64_t>(end);
            if (sourceOffset < 0 || sourceOffset > std::numeric_limits<std::int64_t>::max() - localEnd)
            {
                continue;
            }
            const auto sourceStart = sourceOffset + localStart;
            const auto sourceEnd = sourceOffset + localEnd;

            operations::CycleSourceItem item;
            item.cycleId = *cycleId;
            item.stableKey = availableCycleIds[availableIndex];
            item.sourcePath = cache->sourcePath;
            item.sourceStartSample = sourceStart;
            item.sourceEndSample = sourceEnd;
            item.sampleRate = cache->input.sampleRate();
            item.featuresNeedRefresh = true;
            item.excluded = !workflow.getCycleCuration(item.stableKey).isGood;
            const auto detectionIndex = detectionIndexByCycleId.find(availableCycleIds[availableIndex]);
            if (detectionIndex != detectionIndexByCycleId.end())
            {
                const auto &detectedCycle = cache->detection.cycles[detectionIndex->second];
                const auto &feature = cache->detection.featureMatrix[detectionIndex->second];
                item.featuresNeedRefresh = start != detectedCycle.startSample || end != detectedCycle.endSample;
                item.features.spectralCentroidHz = feature.spectralCentroidHz;
                item.features.f0Hz = feature.estimatedF0Hz;
                item.features.rms = feature.rms;
                item.features.spectralFlatness = feature.spectralFlatness;
                item.features.oddEvenRatio = feature.oddEvenRatio;
                item.features.spectralRolloffHz = feature.spectralRolloffHz;
                item.features.spectralBandwidthHz = feature.spectralBandwidthHz;
            }
            item.samples = dsp::extractLoop(*cache->overview->samples(), start, end);
            snapshot.items.push_back(std::move(item));
        }

        return snapshot;
    }

    return std::nullopt;
}

std::vector<operations::LibraryCycleSource> DataHelpers::libraryCyclesForChain(const MainPanel &panel)
{
    std::vector<operations::LibraryCycleSource> sources;
    if (!panel.hasLibraryIndexState())
    {
        return sources;
    }
    std::unordered_set<std::string> seen;
    for (const auto &chainRef : panel.workflowModel().chainCycleIds())
    {
        if (!seen.insert(chainRef).second)
        {
            continue;
        }
        const auto *entry = pipeline::findLibraryEntry(panel.libraryIndexData(), chainRef);
        if (entry == nullptr)
        {
            continue;
        }
        operations::LibraryCycleSource source;
        source.key = entry->stableCycleKey;
        source.cycleId = entry->cycleId;
        source.wavPath = entry->wavPath;
        source.sourceFile = core::storage::pathFromUtf8(entry->sourceFile);
        source.sourceStartSample = entry->sourceStartSample;
        source.sourceEndSample = entry->sourceEndSample;
        source.features.spectralCentroidHz = entry->spectralCentroidHz;
        source.features.f0Hz = entry->f0Hz;
        source.features.rms = entry->rms;
        sources.push_back(std::move(source));
    }
    return sources;
}

std::optional<int> DataHelpers::parseCycleId(const std::string &label)
{
    constexpr std::string_view prefix = "Cycle ";
    if (label.size() < prefix.size() || label.compare(0, prefix.size(), prefix) != 0)
    {
        return std::nullopt;
    }
    const auto digits = label.substr(prefix.size());
    if (digits.empty())
    {
        return std::nullopt;
    }

    return core::parseInteger<int>(digits, core::constants::kMinValidCycleId);
}

std::optional<CycleDisplayFeatures> DataHelpers::resolveCycleDisplayFeatures(const MainPanel &panel, const int cycleId)
{
    if (cycleId <= core::constants::kNoCycleId)
    {
        return std::nullopt;
    }

    const auto analysisCache = panel.workerCoordinator()->currentAnalysisCache();
    if (analysisCache == nullptr)
    {
        return std::nullopt;
    }

    const auto cycleLabel = WorkflowChainManager::makeCycleLabel(cycleId);
    const auto featureIndex =
        std::find(analysisCache->stableCycleIds.begin(), analysisCache->stableCycleIds.end(), cycleLabel);
    if (featureIndex == analysisCache->stableCycleIds.end())
    {
        return std::nullopt;
    }

    const auto index = static_cast<size_t>(std::distance(analysisCache->stableCycleIds.begin(), featureIndex));
    if (index >= analysisCache->detection.featureMatrix.size())
    {
        return std::nullopt;
    }
    const auto &feature = analysisCache->detection.featureMatrix[index];
    return CycleDisplayFeatures{cycleId, feature.spectralCentroidHz, feature.estimatedF0Hz, feature.rms};
}

std::optional<CycleDisplayFeatures> DataHelpers::resolveChainRefDisplayFeatures(const MainPanel &panel,
                                                                                const std::string &chainRef)
{
    if (WorkflowChainManager::isLibraryChainRef(chainRef))
    {
        if (!panel.hasLibraryIndexState())
        {
            return std::nullopt;
        }
        const auto *entry = pipeline::findLibraryEntry(panel.libraryIndexData(), chainRef);
        if (entry == nullptr)
        {
            return std::nullopt;
        }
        return CycleDisplayFeatures{entry->cycleId, entry->spectralCentroidHz, entry->f0Hz, entry->rms};
    }
    const auto cycleId = WorkflowChainManager::parseCycleIdFromLabel(chainRef);
    return cycleId.has_value() ? resolveCycleDisplayFeatures(panel, *cycleId) : std::nullopt;
}

std::string DataHelpers::formatCycleDisplayLabel(const CycleDisplayFeatures &features)
{
    auto formatMetric = [](const std::optional<float> value, const int precision) {
        if (!value.has_value())
        {
            return std::string(kUnavailableMetricText);
        }
        std::ostringstream stream;
        stream << std::fixed << std::setprecision(precision) << *value;
        return stream.str();
    };

    std::ostringstream row;
    row << "Cycle " << features.cycleId;
    row << " | F0 " << formatMetric(features.f0Hz, kFrequencyDisplayPrecision) << " Hz";
    row << " | RMS " << formatMetric(features.rms, text_codec::kFloatListPrecision);
    row << " | Centroid " << formatMetric(features.centroidHz, kFrequencyDisplayPrecision) << " Hz";
    return row.str();
}

std::unordered_map<std::string, ChainCycleSortFeatures> DataHelpers::buildChainSortFeatureMap(const MainPanel &panel)
{
    std::unordered_map<std::string, ChainCycleSortFeatures> featuresByChainRef;
    for (const auto &chainRef : panel.workflowModel().chainCycleIds())
    {
        if (featuresByChainRef.contains(chainRef))
        {
            continue;
        }
        const auto features = resolveChainRefDisplayFeatures(panel, chainRef);
        if (!features.has_value())
        {
            continue;
        }
        featuresByChainRef.emplace(chainRef,
                                   ChainCycleSortFeatures{features->centroidHz.value_or(0.0f),
                                                          features->f0Hz.value_or(0.0f), features->rms.value_or(0.0f)});
    }
    return featuresByChainRef;
}

bool DataHelpers::resolveFocusedLibraryCycleSamples(MainPanel &panel, std::vector<float> &samples, int &sampleRate,
                                                    std::filesystem::path &sourcePath)
{
    samples.clear();
    sampleRate = core::constants::kDefaultSampleRate;
    sourcePath.clear();
    const auto source = resolveFocusedLibraryAudio(panel);
    if (!source.has_value())
    {
        return false;
    }

    samples = *source->samples;
    sampleRate = source->sampleRate;
    sourcePath = source->sourcePath;
    return !samples.empty();
}

std::vector<float> DataHelpers::focusedCycleSamples(MainPanel &panel)
{
    const auto request = resolveFocusedCyclePreviewRequest(panel);
    if (!request.has_value())
    {
        return {};
    }
    const auto start = request->sourceStartSample;
    const auto end = start + request->sourceSampleCount;
    if (end > static_cast<size_t>(std::numeric_limits<int>::max()))
    {
        return {};
    }
    return dsp::extractLoop(*request->sourceSamples, static_cast<int>(start), static_cast<int>(end));
}

std::optional<app::PreviewRequest> DataHelpers::focusedCyclePreviewRequest(MainPanel &panel)
{
    return resolveFocusedCyclePreviewRequest(panel);
}

std::optional<app::PreviewRequest> DataHelpers::chainCyclePreviewRequest(MainPanel &panel,
                                                                        const std::string &chainRef)
{
    if (const auto cache = panel.currentAnalysisCache(); cache != nullptr)
    {
        if (const auto span = panel.workflowModel().effectiveCycleSpan(chainRef); span.has_value())
        {
            const auto start = std::max(core::constants::kSampleIndexOrigin, span->first);
            const auto end = std::min(static_cast<int>(cache->overview->samples()->size()), span->second);
            if (start < end)
            {
                return app::PreviewRequest{cache->overview->samples(),
                                           static_cast<size_t>(start), static_cast<size_t>(end - start),
                                           cache->input.sampleRate()};
            }
        }
    }
    if (!panel.hasLibraryIndexState())
    {
        return std::nullopt;
    }
    const auto *entry = pipeline::findLibraryEntry(panel.libraryIndexData(), chainRef);
    if (entry == nullptr)
    {
        return std::nullopt;
    }
    io::AudioFileLoader loader;
    const auto decoded = loader.load(entry->wavPath, io::DecodePolicy::libraryCapped());
    if (!decoded)
    {
        return std::nullopt;
    }
    auto mono = decoded.value().getMono();
    if (!mono || mono.value().empty())
    {
        return std::nullopt;
    }
    auto samples = std::make_shared<const std::vector<float>>(std::move(mono.value()));
    const auto count = samples->size();
    return app::PreviewRequest{std::move(samples), 0, count, decoded.value().sampleRate()};
}

int DataHelpers::focusedCycleSampleRate(MainPanel &panel)
{
    if (const auto request = resolveFocusedCyclePreviewRequest(panel); request.has_value())
    {
        return request->sourceSampleRate;
    }

    auto resolveRateFromAnalysisCache = [&panel]() -> std::optional<int> {
        const auto cache = panel.currentAnalysisCache();
        if (cache == nullptr)
        {
            return std::nullopt;
        }
        return cache->input.sampleRate();
    };
    auto resolveRateFromLibraryIndex = [&panel]() -> std::optional<int> {
        const auto source = resolveFocusedLibraryAudio(panel);
        if (!source.has_value())
        {
            return std::nullopt;
        }
        return source->sampleRate;
    };

    const auto rate = panel.focusedLibraryStableKeyData().empty() ? resolveRateFromAnalysisCache()
                                                                  : resolveRateFromLibraryIndex();
    return rate.value_or(core::constants::kDefaultSampleRate);
}

}
