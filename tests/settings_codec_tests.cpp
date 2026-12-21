// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "catch2/catch2.hpp"
#include "test_utils.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>

#include <juce_core/juce_core.h>

#include "core/storage_utils.h"
#include "pipeline/settings.h"
#include "pipeline/settings/settings_codec.h"
#include "pipeline/settings/settings_path_utils.h"

namespace core = david303ttl::wfcTTL::core;
namespace pipeline = david303ttl::wfcTTL::pipeline;
namespace codec = david303ttl::wfcTTL::pipeline::settings;
namespace ui = david303ttl::wfcTTL::ui;

namespace {

constexpr std::int64_t kStateTimestampMs = 1700000000000LL;

[[nodiscard]] pipeline::SettingsData populatedSettings(const std::filesystem::path &root,
                                                       const std::filesystem::path &sourceName)
{
    const auto source = root / sourceName;
    REQUIRE(core::storage::writeUtf8NoBom(source, "RIFF", core::ErrorCode::StorageCommitFailed));

    pipeline::SettingsData settings;
    settings.libraryFolder = root / L"library";
    settings.exportFolder = root / L"exports";
    settings.libraryFilterPresets = {{"Bright leads", "lead", "bright", "100:500", ":2000", "0.1:"}};
    settings.recentFiles = {source};
    settings.activeSourcePath = source;
    settings.previewGainDb = -7.5f;
    settings.previewMuted = true;
    settings.previewOutputDeviceId = "device-7";
    settings.inputLimits.audioMiB = 512;
    settings.detection.mode = david303ttl::wfcTTL::detection::Mode::AllScw;
    settings.detection.minCycleRms = 1.0e-6f;
    settings.detection.cycleLengthTolerance = 0.1f;
    settings.selection.seed = 99;
    settings.selection.prefilterRules.minConfidence = 0.3f;
    settings.selection.prefilterRules.f0RangeHz = std::make_pair(40.0f, 900.5f);
    settings.exportSettings.targetLengthCycles = true;
    settings.exportSettings.cycleFilenameTemplate = "{export}_{group}{id}";
    settings.detectTabTier = ui::SettingsTier::Advanced;

    ui::PerFileWorkflowState state;
    state.sourcePath = source;
    state.region.regionStartSeconds = 1.25;
    state.region.regionEndSeconds = 5.0;
    state.region.usesPresetDuration = false;
    state.region.viewportEndSeconds = 10.0;
    state.updatedAtEpochMs = kStateTimestampMs;
    settings.perFileWorkflowStates = {state};
    return settings;
}

[[nodiscard]] std::string edited(const std::string &text, const std::function<void(juce::DynamicObject &)> &edit)
{
    auto document = juce::JSON::parse(juce::String::fromUTF8(text.c_str()));
    edit(*document.getDynamicObject());
    return juce::JSON::toString(document).toStdString();
}

}

TEST_CASE("Settings codec", "[pipeline][settings]")
{
    for (const auto &[root, sourceName] :
         {std::pair{wfcttl::tests::uniqueTempRoot("settings_codec"), std::filesystem::path(L"source.wav")},
          std::pair{wfcttl::tests::uniqueNonAsciiTempRoot("settings_codec"),
                    std::filesystem::path(L"\u017ar\u00f3d\u0142o_\u65e5\u672c.wav")}})
    {
        const auto settings = populatedSettings(root, sourceName);
        pipeline::LoadDiagnostics diagnostics;
        const auto read = codec::readSettings(codec::writeSettings(settings), diagnostics);
        REQUIRE(read.has_value());
        REQUIRE_FALSE(diagnostics.hasIssues());
        REQUIRE(*read == settings);
    }

    const auto valid =
        codec::writeSettings(populatedSettings(wfcttl::tests::uniqueTempRoot("settings_reject"), L"source.wav"));
    const auto rejection = [](const std::string &text) {
        pipeline::LoadDiagnostics diagnostics;
        REQUIRE_FALSE(codec::readSettings(text, diagnostics).has_value());
        REQUIRE(diagnostics.errors.size() == 1U);
        return diagnostics.errors.front();
    };

    REQUIRE(rejection("not json").find("not a JSON object") != std::string::npos);
    REQUIRE(rejection(edited(valid, [](auto &root) { root.setProperty("schema_version", "0.0.0"); }))
                .find("schema_version") != std::string::npos);
    REQUIRE(rejection(edited(valid, [](auto &root) {
                root.getProperty("detection").getDynamicObject()->removeProperty("mode");
            })).find("'detection.mode' is missing") != std::string::npos);
    REQUIRE(rejection(edited(valid, [](auto &root) {
                root.getProperty("selection").getDynamicObject()->setProperty("seed", "7");
            })).find("'selection.seed' must be an integer") != std::string::npos);
    REQUIRE(rejection(edited(valid, [](auto &root) {
                root.getProperty("export").getDynamicObject()->setProperty("dither_mode", "Loud");
            })).find("'export.dither_mode'") != std::string::npos);

    using codec::sanitizeFolderPath;
    const auto root = wfcttl::tests::uniqueTempRoot("sanitize_folders");
    REQUIRE(sanitizeFolderPath(LR"(relative\library)").empty());
    REQUIRE(sanitizeFolderPath(L"  " + (root / "Music" / "." / "Library" / ".." / "Exports").wstring() + L"\\  ") ==
            root / "Music" / "Exports");
    REQUIRE(sanitizeFolderPath(root / "bad|name").empty());
    REQUIRE(sanitizeFolderPath(root / "trailing.").empty());

    auto relativeLibrary = populatedSettings(root, L"source.wav");
    relativeLibrary.libraryFolder = L"relative/library";
    pipeline::LoadDiagnostics relativeDiagnostics;
    const auto sanitized = codec::readSettings(codec::writeSettings(relativeLibrary), relativeDiagnostics);
    REQUIRE(sanitized.has_value());
    REQUIRE(sanitized->libraryFolder.empty());
    REQUIRE(std::any_of(relativeDiagnostics.warnings.begin(), relativeDiagnostics.warnings.end(),
                        [](const std::string &warning) { return warning.find("library_folder") != std::string::npos; }));

    const auto presetSource = populatedSettings(root, L"source.wav");
    const pipeline::Settings preset{presetSource.detection, presetSource.selection, presetSource.exportSettings};
    const auto text = codec::writePreset(preset);
    REQUIRE(text.find("library_folder") == std::string::npos);

    std::string error;
    const auto presetRead = codec::readPreset(text, error);
    REQUIRE(presetRead.has_value());
    REQUIRE(presetRead->detection == preset.detection);
    REQUIRE(presetRead->selection == preset.selection);
    REQUIRE(presetRead->exportSettings == preset.exportSettings);

    REQUIRE_FALSE(codec::readPreset(edited(text, [](auto &root) { root.removeProperty("selection"); }), error));
    REQUIRE(error.find("'selection' is missing") != std::string::npos);
}
