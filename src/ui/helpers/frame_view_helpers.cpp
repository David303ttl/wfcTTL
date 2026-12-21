// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/frame_view_helpers.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "app/preview_request.h"
#include "core/constants.h"
#include "core/storage_utils.h"
#include "ui/helpers/data_helpers.h"
#include "ui/main-panel.h"
#include "ui/ui_constants.h"

namespace david303ttl::wfcTTL::ui::helpers {

namespace {
constexpr int kDetectCyclePreviewMinSamples = 2048;
constexpr size_t kDetectCycleMinimumSampleCount = 2U;
constexpr float kDetectCyclePreviewNormalizeHeadroom = 0.95f;
constexpr float kAudioSampleClampMin = -1.0f;
constexpr float kAudioSampleClampMax = 1.0f;
constexpr float kNoPeakThreshold = 0.0f;

void normalizeCycleSamples(std::vector<float> &samples)
{
    float peak = kNoPeakThreshold;
    for (const auto sample : samples)
    {
        peak = std::max(peak, std::abs(sample));
    }
    if (peak <= kNoPeakThreshold)
    {
        return;
    }

    const auto gain = kDetectCyclePreviewNormalizeHeadroom / peak;
    for (auto &sample : samples)
    {
        sample = std::clamp(sample * gain, kAudioSampleClampMin, kAudioSampleClampMax);
    }
}

}

void detail::buildTiledCycle(std::vector<float> sourceCycle, std::vector<float> &displayCycle, std::vector<int> &cycleBoundaries)
{
    displayCycle = std::move(sourceCycle);
    normalizeCycleSamples(displayCycle);
    const auto normalizedCycle = displayCycle;
    cycleBoundaries.clear();
    cycleBoundaries.push_back(core::constants::kCycleBoundaryOrigin);
    while (static_cast<int>(displayCycle.size()) < kDetectCyclePreviewMinSamples)
    {
        const auto nextBoundary = static_cast<int>(displayCycle.size());
        cycleBoundaries.push_back(nextBoundary);
        displayCycle.insert(displayCycle.end(), normalizedCycle.begin(), normalizedCycle.end());
    }
    const auto finalBoundary = static_cast<int>(displayCycle.size());
    if (cycleBoundaries.empty() || cycleBoundaries.back() != finalBoundary)
    {
        cycleBoundaries.push_back(finalBoundary);
    }
}

void FrameViewHelpers::clearFrameViews(MainPanel &panel)
{
    panel.setDetectBoundaryEditModeEnabled(false);
    panel.detectView().detectFrameView().clear();
    panel.libraryView().frameView().clear();
    panel.exportView().frameView().clear();
    panel.lastExportFrameViewSignatureData().clear();
    panel.lastDetectScopeCycleIdState() = ::david303ttl::wfcTTL::ui::constants::kInvalidFocusedCycleId;
    panel.lastDetectScopeSourcePathData().clear();
    panel.lastLibraryScopeCycleIdState() = ::david303ttl::wfcTTL::ui::constants::kInvalidFocusedCycleId;
    panel.lastLibraryScopeSourcePathData().clear();
}

void FrameViewHelpers::refreshScopeFromFocus(MainPanel &panel, FrameViewComponent &view, int &lastScopeCycleId,
                                             std::filesystem::path &lastScopeSourcePath, const bool resetViewportAfterRender)
{
    const auto cache = panel.currentAnalysisCache();
    if (cache == nullptr)
    {
        std::vector<float> librarySamples;
        int librarySampleRate = core::constants::kDefaultSampleRate;
        std::filesystem::path librarySourcePath;
        if (DataHelpers::resolveFocusedLibraryCycleSamples(panel, librarySamples, librarySampleRate, librarySourcePath) &&
            librarySamples.size() >= kDetectCycleMinimumSampleCount)
        {
            std::vector<float> displayCycle;
            std::vector<int> cycleBoundaries;
            detail::buildTiledCycle(librarySamples, displayCycle, cycleBoundaries);
            view.setSamples(std::move(displayCycle));
            view.setBoundaries(cycleBoundaries);
            view.setSampleRate(static_cast<float>(librarySampleRate));
            if (resetViewportAfterRender)
            {
                view.resetViewport();
            }
            lastScopeCycleId = panel.workflowModel().focusedCycleId();
            lastScopeSourcePath = librarySourcePath;
            return;
        }
    }

    if (cache == nullptr)
    {
        view.clear();
        lastScopeCycleId = ::david303ttl::wfcTTL::ui::constants::kInvalidFocusedCycleId;
        lastScopeSourcePath.clear();
        return;
    }

    const auto focusedCycleId = panel.workflowModel().focusedCycleId();
    if (focusedCycleId >= core::constants::kMinValidCycleId)
    {
        const auto selectedCycle = DataHelpers::focusedCycleSamples(panel);
        if (selectedCycle.size() >= kDetectCycleMinimumSampleCount)
        {
            std::vector<float> displayCycle;
            std::vector<int> cycleBoundaries;
            detail::buildTiledCycle(selectedCycle, displayCycle, cycleBoundaries);

            view.setSamples(std::move(displayCycle));
            view.setBoundaries(cycleBoundaries);
            view.setSampleRate(static_cast<float>(DataHelpers::focusedCycleSampleRate(panel)));
            if (resetViewportAfterRender)
            {
                view.resetViewport();
            }
            lastScopeCycleId = focusedCycleId;
            lastScopeSourcePath = cache->sourcePath;
            return;
        }
    }

    view.setOverviewSummary(cache->overview);
    view.setBoundaries(cache->detection.boundaries);
    view.setSampleRate(static_cast<float>(cache->input.sampleRate()));
    if (resetViewportAfterRender)
    {
        view.resetViewport();
    }
    lastScopeCycleId = focusedCycleId;
    lastScopeSourcePath = cache->sourcePath;
}

void FrameViewHelpers::refreshDetectScopeFromFocus(MainPanel &panel)
{
    if (panel.detectBoundaryEditModeEnabledState())
    {
        const auto cache = panel.currentAnalysisCache();
        if (cache == nullptr)
        {
            panel.detectView().detectFrameView().clear();
            panel.lastDetectScopeCycleIdState() = ::david303ttl::wfcTTL::ui::constants::kInvalidFocusedCycleId;
            panel.lastDetectScopeSourcePathData().clear();
            return;
        }
        auto &frame = panel.detectView().detectFrameView();
        const auto enteringSourceView = frame.sampleCount() != static_cast<int>(cache->overview->samples()->size());
        frame.setOverviewSummary(cache->overview);
        frame.setSampleRate(static_cast<float>(cache->input.sampleRate()));
        frame.setBoundaryEditMinSpacingSamples(constants::kBoundaryEditMinSpacingSamplesMin);
        frame.setBoundarySnapToZeroCrossingEnabled(panel.detectBoundarySnapToZeroCrossingEnabledState());
        const auto id = WorkflowChainManager::makeCycleLabel(panel.workflowModel().focusedCycleId());
        const auto span = panel.focusedCycleOriginState() == MainPanel::FocusedCycleOrigin::AnalyzeList
                              ? panel.workflowModel().effectiveCycleSpan(id)
                              : std::nullopt;
        frame.setBoundaries(span ? std::vector<int>{span->first, span->second} : std::vector<int>{});
        frame.setBoundaryEditingEnabled(span.has_value());
        if (span && (enteringSourceView ||
                     panel.lastDetectScopeCycleIdState() != panel.workflowModel().focusedCycleId()))
        {
            frame.setScrollOffset(static_cast<int>(static_cast<float>(span->first) * frame.zoomLevel()));
        }
        panel.lastDetectScopeCycleIdState() = panel.workflowModel().focusedCycleId();
        panel.lastDetectScopeSourcePathData() = cache->sourcePath;
        return;
    }
    refreshScopeFromFocus(panel, panel.detectView().detectFrameView(), panel.lastDetectScopeCycleIdState(), panel.lastDetectScopeSourcePathData(),
                          true);
}

void FrameViewHelpers::refreshLibraryScopeFromFocus(MainPanel &panel)
{
    refreshScopeFromFocus(panel, panel.libraryView().frameView(), panel.lastLibraryScopeCycleIdState(), panel.lastLibraryScopeSourcePathData(),
                          false);
}

void FrameViewHelpers::refreshExportChainView(MainPanel &panel)
{
    auto &view = panel.exportView().frameView();
    auto &lastSignature = panel.lastExportFrameViewSignatureData();
    const auto &workflow = panel.workflowModel();
    const auto exportSettings = workflow.exportSettings();
    const auto cyclesPerChain = static_cast<size_t>(std::max(0, workflow.selectionSettings().targetCount));
    const auto &chain = workflow.chainCycleIds();
    const auto chainCount = cyclesPerChain == 0 || chain.size() < cyclesPerChain
                                ? size_t{0}
                                : static_cast<size_t>(std::max(1, workflow.effectiveChainMultiplier()));
    const auto coveredChains = cyclesPerChain == 0 ? size_t{0} : chain.size() / cyclesPerChain;
    auto &selector = panel.exportView().chainSelector();
    if (static_cast<size_t>(selector.getNumItems()) != chainCount)
    {
        const auto previous = selector.getSelectedId();
        selector.clear(juce::dontSendNotification);
        for (size_t index = 0; index < chainCount; ++index)
            selector.addItem("Chain " + juce::String(index + 1) + " of " + juce::String(chainCount),
                             static_cast<int>(index + 1));
        selector.setSelectedId(std::clamp(previous, 1, std::max(1, static_cast<int>(chainCount))),
                               juce::dontSendNotification);
    }
    selector.setEnabled(chainCount > 1);
    const auto chainIndex = chainCount == 0 ? size_t{0} : static_cast<size_t>(std::max(1, selector.getSelectedId()) - 1);
    const auto first = chainIndex * cyclesPerChain;
    const auto pickedAtExport = chainCount > 0 && chainIndex >= coveredChains;
    const auto count = chainCount == 0 || pickedAtExport ? size_t{0} : cyclesPerChain;

    const auto cache = panel.currentAnalysisCache();
    std::ostringstream signature;
    signature << chainIndex << '|' << exportSettings.frameLength << '|' << exportSettings.sampleRate << '|'
              << static_cast<int>(exportSettings.resamplerPolicy) << '|'
              << (cache != nullptr ? core::storage::pathToUtf8(cache->sourcePath) : std::string{}) << '|';
    for (size_t index = first; index < first + count; ++index)
    {
        signature << chain[index] << ':';
        if (const auto span = workflow.effectiveCycleSpan(chain[index]); span.has_value())
            signature << span->first << ',' << span->second;
        signature << ';';
    }
    const auto nextSignature = signature.str();
    if (nextSignature == lastSignature)
        return;
    lastSignature = nextSignature;
    panel.exportView().frameViewCaption().setText(
        pickedAtExport ? juce::String("Picked from the remaining detected cycles when you export.")
        : count == 0   ? "Chains appear here once the export chain holds " + juce::String(cyclesPerChain) + " cycles."
                       : "As exported: " + juce::String(count) + " cycles x " +
                         juce::String(exportSettings.frameLength) + " samples",
        juce::dontSendNotification);

    auto preparation = exportSettings.toPackagerConfig({}, {}, static_cast<int>(count));
    std::vector<float> samples;
    std::vector<int> boundaries;
    samples.reserve(count * static_cast<size_t>(std::max(0, exportSettings.frameLength)));
    for (size_t index = first; index < first + count; ++index)
    {
        auto request = DataHelpers::chainCyclePreviewRequest(panel, chain[index]);
        if (!request.has_value())
            continue;
        request->preparation = preparation;
        auto frame = app::preparePreviewAudio(*request, preparation.sampleRate);
        if (!frame)
            continue;
        boundaries.push_back(static_cast<int>(samples.size()));
        samples.insert(samples.end(), frame.value().begin(), frame.value().end());
    }
    if (samples.empty())
    {
        view.clear();
        return;
    }
    boundaries.push_back(static_cast<int>(samples.size()));
    view.setSamples(std::move(samples));
    view.setBoundaries(boundaries);
    view.setSampleRate(static_cast<float>(preparation.sampleRate));
    view.resetViewport();
}

}
