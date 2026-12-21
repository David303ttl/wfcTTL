// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/import/import_controller.h"

#include <cmath>
#include <optional>

#include "ui/helpers/path_helpers.h"
#include "ui/tabs/import/import_model.h"
#include "ui/tabs/import/import_view.h"

namespace david303ttl::wfcTTL::ui::import {

namespace {
constexpr char kImportChooserTitle[] = "Import source files";
constexpr int kNoSelection = -1;
constexpr int kNoSamples = 0;
constexpr double kNoSampleRateHz = 0.0;
constexpr int64_t kMinLockedRegionLengthSamples = 1;
constexpr int kPresetRegion15s = 15;
constexpr int kPresetRegion30s = 30;
constexpr int kPresetRegion60s = 60;

[[nodiscard]] juce::String importChooserWildcard()
{
    juce::StringArray patterns;
    for (const auto extension : david303ttl::wfcTTL::core::constants::kImportAudioExtensions)
    {
        patterns.add("*" + juce::String(extension.data(), extension.size()));
    }
    return patterns.joinIntoString(";");
}

[[nodiscard]] double resolveRegionSampleRate(ImportView &view) noexcept
{
    return static_cast<double>(view.importFrameView().sampleRate());
}

void persistCurrentFileState(david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort,
                             ImportView &view, bool usesPresetDuration, int presetDurationSeconds) noexcept
{
    const auto sampleRate = resolveRegionSampleRate(view);
    if (sampleRate <= kNoSampleRateHz)
    {
        return;
    }
    persistencePort.saveCurrentFileState(sampleRate, usesPresetDuration, presetDurationSeconds);
}

}

ImportController::ImportController(ImportModel &model, ImportView &view,
                                   david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort,
                                   david303ttl::wfcTTL::ui::IWorkflowPersistencePort &persistencePort)
    : model_(model), view_(view), importPort_(importPort), persistencePort_(persistencePort)
{
    view_.setPresetRangeLockToggleState(presetRangeLockEnabled_);
}

void ImportController::initialize()
{
    view_.onSourceButtonClicked = [this]() { handleSourceButtonClicked(); };
    view_.onQueuedSourceActivated = [this]() { handleQueuedSourceActivated(); };
    view_.onFilesDropped = [this](const juce::StringArray &files) {
        std::vector<std::filesystem::path> paths;
        paths.reserve(static_cast<size_t>(files.size()));
        for (const auto &file : files)
            paths.push_back(helpers::pathFromJuceFile(juce::File(file)));
        model_.dropSources(paths);
    };
    view_.onClearClicked = [this]() { handleClearClicked(); };
    view_.onDeleteRecentClicked = [this]() { handleDeleteRecentClicked(); };
    view_.onUseRegionToggled = [this](bool enabled) { handleUseRegionToggled(enabled); };
    view_.onPresetRangeLockToggled = [this](bool enabled) { handlePresetRangeLockToggled(enabled); };
    view_.onResetRegionClicked = [this]() { handleResetRegionClicked(); };
    
    view_.onRegion15sClicked = [this]() { handleRegionPreset(kPresetRegion15s); };
    view_.onRegion30sClicked = [this]() { handleRegionPreset(kPresetRegion30s); };
    view_.onRegion60sClicked = [this]() { handleRegionPreset(kPresetRegion60s); };
    
    view_.onGoToRegionStartClicked = [this]() { handleGoToRegionStart(); };
    view_.onGoToRegionEndClicked = [this]() { handleGoToRegionEnd(); };
    view_.onFitFullFileClicked = [this]() { handleFitFullFile(); };
    view_.onFitRegionClicked = [this]() { handleFitRegion(); };

    regionSelectionCallback_ = [this](const RegionSelection &region) {
        handleRegionSelectionChanged(region);
    };
    view_.importFrameView().setRegionSelectionChangeCallback(regionSelectionCallback_);

}

void ImportController::handleSourceButtonClicked()
{
    importChooser_ = std::make_unique<juce::FileChooser>(kImportChooserTitle, juce::File(), importChooserWildcard());

    constexpr auto chooserFlags = juce::FileBrowserComponent::openMode |
                                  juce::FileBrowserComponent::canSelectFiles |
                                  juce::FileBrowserComponent::canSelectMultipleItems;

    importChooser_->launchAsync(chooserFlags, [this](const juce::FileChooser &chooser) {
        std::vector<std::filesystem::path> sources;
        const auto files = chooser.getResults();
        sources.reserve(static_cast<size_t>(files.size()));
        for (const auto &file : files)
        {
            sources.push_back(helpers::pathFromJuceFile(file));
        }

        if (!sources.empty())
        {
            model_.importSources(sources);
        }

        importChooser_.reset();
    });
}

void ImportController::handleQueuedSourceActivated()
{
    model_.activateNextQueuedSource();
}

void ImportController::handleClearClicked()
{
    model_.clearSource();
}

void ImportController::handleDeleteRecentClicked()
{
    const int selectedRow = view_.getSelectedRecentIndex();
    if (selectedRow > kNoSelection)
    {
        model_.removeRecentFileByIndex(selectedRow);
    }
}

void ImportController::handleUseRegionToggled(bool useRegion)
{
    model_.setAnalysisRegionEnabled(useRegion);
    const bool usesPresetDuration = presetRangeLockEnabled_ && lockedPresetDurationSeconds_ > 0;
    persistCurrentFileState(persistencePort_, view_, usesPresetDuration, lockedPresetDurationSeconds_);
}

void ImportController::handlePresetRangeLockToggled(const bool enabled)
{
    presetRangeLockEnabled_ = enabled;
    applyPresetRangeLockToView();

    if (!presetRangeLockEnabled_)
    {
        persistCurrentFileState(persistencePort_, view_, false, lockedPresetDurationSeconds_);
        return;
    }

    if (lockedPresetDurationSeconds_ <= 0)
    {
        persistCurrentFileState(persistencePort_, view_, true, kPresetRegion30s);
        return;
    }

    persistCurrentFileState(persistencePort_, view_, true, lockedPresetDurationSeconds_);
}

void ImportController::handleResetRegionClicked()
{
    model_.resetAnalysisRegion();
    lockedPresetDurationSeconds_ = 0;
    view_.importFrameView().setRegionLengthLockSamples(std::nullopt);
    persistCurrentFileState(persistencePort_, view_, false, kPresetRegion30s);
}

void ImportController::handleRegionSelectionChanged(const RegionSelection &region)
{
    const int sampleCount = view_.importFrameView().sampleCount();
    if (sampleCount > kNoSamples)
    {
        static_cast<void>(
            model_.setAnalysisRegion(region.startSample, region.endSample, sampleCount));
    }

    persistCurrentFileState(persistencePort_, view_,
                            presetRangeLockEnabled_ && lockedPresetDurationSeconds_ > 0,
                            lockedPresetDurationSeconds_);
}

void ImportController::handleRegionPreset(int seconds)
{
    const auto start = model_.region().first;
    const double sampleRate = resolveRegionSampleRate(view_);
    
    if (sampleRate <= kNoSampleRateHz)
    {
        return;
    }
    
    const auto durationSamples = static_cast<int64_t>(seconds * sampleRate);
    const auto newEnd = start + durationSamples;
    
    const int sourceLength = view_.importFrameView().sampleCount();
    if (sourceLength > kNoSamples)
    {
        model_.setAnalysisRegion(start, newEnd, sourceLength);
    }

    lockedPresetDurationSeconds_ = seconds;
    applyPresetRangeLockToView();
    const bool usesPresetDuration = presetRangeLockEnabled_ && lockedPresetDurationSeconds_ > 0;
    persistCurrentFileState(persistencePort_, view_, usesPresetDuration, lockedPresetDurationSeconds_);
}

void ImportController::handleGoToRegionStart()
{
    view_.importFrameView().centerOnSample(static_cast<int>(model_.region().first));
}

void ImportController::handleGoToRegionEnd()
{
    view_.importFrameView().centerOnSample(static_cast<int>(model_.region().second));
}

void ImportController::handleFitFullFile()
{
    auto &frame = view_.importFrameView();
    frame.fitSampleRange(0, frame.sampleCount());
}

void ImportController::handleFitRegion()
{
    auto &frame = view_.importFrameView();
    const auto [start, end] = model_.region();
    frame.fitSampleRange(static_cast<int>(start), static_cast<int>(end));
}

void ImportController::restorePresetLock()
{
    const auto snapshot = persistencePort_.currentFileWorkingRegionSnapshot();
    presetRangeLockEnabled_ = snapshot.has_value() ? snapshot->usesPresetDuration : true;
    lockedPresetDurationSeconds_ = snapshot.has_value() ? snapshot->presetDurationSeconds : 0;
    view_.setPresetRangeLockToggleState(presetRangeLockEnabled_);
    applyPresetRangeLockToView();
}

void ImportController::applyPresetRangeLockToView()
{
    if (!presetRangeLockEnabled_ || lockedPresetDurationSeconds_ <= 0)
    {
        view_.importFrameView().setRegionLengthLockSamples(std::nullopt);
        return;
    }

    const auto sampleRate = resolveRegionSampleRate(view_);
    if (sampleRate <= kNoSampleRateHz)
    {
        view_.importFrameView().setRegionLengthLockSamples(std::nullopt);
        return;
    }

    const auto lockedLengthSamples = static_cast<int>(
        std::max<int64_t>(kMinLockedRegionLengthSamples,
                          static_cast<int64_t>(std::llround(sampleRate * lockedPresetDurationSeconds_))));
    view_.importFrameView().setRegionLengthLockSamples(lockedLengthSamples);
}

}
