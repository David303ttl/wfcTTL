// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"

#include <utility>
#include <vector>

#include "core/audio_buffer.h"
#include "ui/frame_view.h"
#include "ui/helpers/view_state_manager.h"
#include "ui/workflow_model.h"

namespace ui = david303ttl::wfcTTL::ui;
namespace detection = david303ttl::wfcTTL::detection;

namespace {
constexpr int kComponentWidth = 480;
constexpr int kComponentHeight = 180;
constexpr float kLibraryViewportZoom = 3.5f;
constexpr int kLibraryViewportScroll = 72;
constexpr size_t kViewportSampleCount = 1024U;
constexpr int kAnalysisSampleRate = 48'000;
constexpr size_t kSampleCount = 8U;
constexpr size_t kCycleCount = 2U;
constexpr int kBoundaryStartSample = 0;
constexpr int kBoundaryMidSample = 4;
constexpr int kBoundaryEndSample = 8;
constexpr int kBoundarySpanSamples = 4;
constexpr size_t kExpectedDetectBoundaryCount = 3U;
constexpr float kSampleA = 0.1f;
constexpr float kSampleB = 0.2f;
constexpr float kSampleC = 0.3f;
constexpr float kSampleD = 0.4f;
constexpr float kSampleE = 0.5f;
constexpr float kSampleF = 0.6f;
constexpr float kSampleG = 0.7f;
constexpr float kSampleH = 0.8f;
constexpr float kResetZoom = 1.0f;
constexpr int kResetScroll = 0;
constexpr float kDetectViewportZoom = 3.0f;
constexpr int kDetectViewportScroll = 45;
constexpr float kExportViewportZoom = 8.0f;
constexpr int kExportViewportScroll = 90;
}

TEST_CASE("ViewStateManager", "[ui][view_state][analysis]")
{
    ui::WorkflowModel workflow;
    REQUIRE(workflow.selectTab(ui::WorkflowTab::CycleLibrary));

    ui::FrameViewComponent detectFrameView;
    ui::FrameViewComponent libraryFrameView;
    ui::FrameViewComponent exportFrameView;
    detectFrameView.setSize(kComponentWidth, kComponentHeight);
    libraryFrameView.setSize(kComponentWidth, kComponentHeight);
    exportFrameView.setSize(kComponentWidth, kComponentHeight);
    detectFrameView.setSamples(std::vector<float>(kViewportSampleCount, 0.0f));
    libraryFrameView.setSamples(std::vector<float>(kViewportSampleCount, 0.0f));
    exportFrameView.setSamples(std::vector<float>(kViewportSampleCount, 0.0f));
    libraryFrameView.setZoomLevel(kLibraryViewportZoom);
    libraryFrameView.setScrollOffset(kLibraryViewportScroll);

    ui::helpers::ViewUpdateContext context{
        &workflow,
        &detectFrameView,
        &libraryFrameView,
        &exportFrameView,
        false,
        false,
    };

    ui::helpers::ViewStateManager::saveCurrentViewport(context);

    const auto savedViewport = workflow.libraryViewport();
    REQUIRE(savedViewport.zoomLevel == Approx(kLibraryViewportZoom));
    REQUIRE(savedViewport.scrollOffset == kLibraryViewportScroll);

    workflow.setDetectViewport({kDetectViewportZoom, kDetectViewportScroll});
    workflow.setExportViewport({kExportViewportZoom, kExportViewportScroll});
    REQUIRE(workflow.detectViewport().zoomLevel == Approx(kDetectViewportZoom));
    REQUIRE(workflow.detectViewport().scrollOffset == kDetectViewportScroll);
    REQUIRE(workflow.exportViewport().zoomLevel == Approx(kExportViewportZoom));
    REQUIRE(workflow.exportViewport().scrollOffset == kExportViewportScroll);

    libraryFrameView.setZoomLevel(kResetZoom);
    libraryFrameView.setScrollOffset(kResetScroll);

    ui::helpers::ViewStateManager::restoreCurrentViewport(context);

    REQUIRE(libraryFrameView.zoomLevel() == Approx(kLibraryViewportZoom));
    REQUIRE(libraryFrameView.scrollOffset() == kLibraryViewportScroll);

    const auto firstId = ui::WorkflowChainManager::makeCycleLabel(1);
    const auto secondId = ui::WorkflowChainManager::makeCycleLabel(2);
    workflow.importSources({"audio/source.wav"});
    REQUIRE(workflow.beginOperation(ui::WorkerOperation::Analyze));
    ui::DetectionCandidateSet candidates{
        static_cast<int>(kSampleCount),
        {{firstId, kBoundaryStartSample, kBoundaryMidSample},
         {secondId, kBoundaryMidSample, kBoundaryEndSample}}};
    workflow.completeOperation(ui::WorkerOperation::Analyze, true, std::nullopt, std::nullopt, std::move(candidates));

    detectFrameView.setSamples(std::vector<float>(kSampleCount, 0.0f));
    libraryFrameView.setSamples(std::vector<float>(kSampleCount, 0.0f));
    exportFrameView.setSamples(std::vector<float>(kSampleCount, 0.0f));

    auto bufferResult = david303ttl::wfcTTL::core::AudioBuffer::create(
        std::vector<float>{kSampleA, kSampleB, kSampleC, kSampleD, kSampleE, kSampleF, kSampleG, kSampleH},
        kAnalysisSampleRate, 1, static_cast<int>(kSampleCount));
    REQUIRE(bufferResult);

    detection::DetectionResult detectionResult;
    detectionResult.boundaries = {kBoundaryStartSample, kBoundaryMidSample, kBoundaryEndSample};
    detectionResult.cycles.resize(kCycleCount);
    detectionResult.cycles[0].index = 0;
    detectionResult.cycles[0].startSample = kBoundaryStartSample;
    detectionResult.cycles[0].endSample = kBoundaryMidSample;
    detectionResult.cycles[0].lengthSamples = kBoundarySpanSamples;
    detectionResult.cycles[1].index = 1;
    detectionResult.cycles[1].startSample = kBoundaryMidSample;
    detectionResult.cycles[1].endSample = kBoundaryEndSample;
    detectionResult.cycles[1].lengthSamples = kBoundarySpanSamples;

    ui::operations::AnalysisData cache{
        bufferResult.value(),
        std::make_shared<const ui::MinMaxPyramid>(
            std::make_shared<const std::vector<float>>(bufferResult.value().samples())),
        std::move(detectionResult),
        "audio/source.wav",
        {firstId, secondId},
    };

    ui::helpers::ViewStateManager::updateFromAnalysis(context, cache);

    REQUIRE(detectFrameView.sampleCount() == static_cast<int>(kSampleCount));
    REQUIRE(detectFrameView.sampleRate() == Approx(static_cast<float>(kAnalysisSampleRate)));
    REQUIRE(detectFrameView.boundaries().size() == kExpectedDetectBoundaryCount);
    REQUIRE(detectFrameView.boundaries()[0] == kBoundaryStartSample);
    REQUIRE(detectFrameView.boundaries()[1] == kBoundaryMidSample);
    REQUIRE(detectFrameView.boundaries()[2] == kBoundaryEndSample);
    REQUIRE(detectFrameView.zoomLevel() == Approx(kResetZoom));
    REQUIRE(detectFrameView.scrollOffset() == kResetScroll);

    REQUIRE(libraryFrameView.sampleCount() == static_cast<int>(kSampleCount));
    REQUIRE(libraryFrameView.sampleRate() == Approx(static_cast<float>(kAnalysisSampleRate)));
    REQUIRE(libraryFrameView.boundaries().size() == kExpectedDetectBoundaryCount);
    REQUIRE(libraryFrameView.boundaries()[1] == kBoundaryMidSample);
    REQUIRE(libraryFrameView.zoomLevel() == Approx(kResetZoom));
    REQUIRE(libraryFrameView.scrollOffset() == kResetScroll);
}
