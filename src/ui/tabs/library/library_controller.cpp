// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/library/library_controller.h"

#include <algorithm>
#include <array>
#include <sstream>

#include "ui/helpers/path_helpers.h"
#include "ui/ui_constants.h"
#include "ui/workflow_chain_manager.h"
#include "ui/main-panel.h"
#include "ui/tabs/library/library_model.h"
#include "ui/tabs/library/library_view.h"

namespace david303ttl::wfcTTL::ui::tabs {

namespace {
constexpr int kSortModeFirstItemId = 20;
constexpr int kSourceSortModeDescOffset = 8;
constexpr int kSourceSortModeAscOffset = 9;
constexpr int kDefaultLibraryCycleRow = david303ttl::wfcTTL::ui::constants::kListFirstRow;
constexpr int kFilterPresetItemIdBase = 300;

struct SortModeChoice
{
    int itemId{0};
    const char *label{""};
    ChainSortMode mode{ChainSortMode::CycleIdDescending};
};

constexpr std::array kLibrarySortModeChoices{
    SortModeChoice{kSortModeFirstItemId, "Cycle ID Desc", ChainSortMode::CycleIdDescending},
    SortModeChoice{kSortModeFirstItemId + 1, "Cycle ID Asc", ChainSortMode::CycleIdAscending},
    SortModeChoice{kSortModeFirstItemId + 2, "Centroid Desc", ChainSortMode::CentroidDescending},
    SortModeChoice{kSortModeFirstItemId + 3, "Centroid Asc", ChainSortMode::CentroidAscending},
    SortModeChoice{kSortModeFirstItemId + 4, "F0 Desc", ChainSortMode::F0Descending},
    SortModeChoice{kSortModeFirstItemId + 5, "F0 Asc", ChainSortMode::F0Ascending},
    SortModeChoice{kSortModeFirstItemId + 6, "RMS Desc", ChainSortMode::RmsDescending},
    SortModeChoice{kSortModeFirstItemId + 7, "RMS Asc", ChainSortMode::RmsAscending},
    SortModeChoice{kSortModeFirstItemId + kSourceSortModeDescOffset, "Source Desc", ChainSortMode::SourceDescending},
    SortModeChoice{kSortModeFirstItemId + kSourceSortModeAscOffset, "Source Asc", ChainSortMode::SourceAscending}};

[[nodiscard]] std::vector<std::string> parseCsvTags(const std::string &csv)
{
    std::vector<std::string> tags;
    std::stringstream stream(csv);
    std::string token;
    while (std::getline(stream, token, ','))
    {
        const auto first = token.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
        {
            continue;
        }
        const auto last = token.find_last_not_of(" \t\r\n");
        if (last == std::string::npos || last < first)
        {
            continue;
        }
        tags.push_back(token.substr(first, last - first + 1U));
    }
    return tags;
}

[[nodiscard]] std::string joinTags(const std::vector<std::string> &tags)
{
    std::ostringstream stream;
    for (size_t i = 0; i < tags.size(); ++i)
    {
        if (i > 0U)
        {
            stream << ", ";
        }
        stream << tags[i];
    }
    return stream.str();
}
}

LibraryController::LibraryController(LibraryModel &model, LibraryView &view,
                                     david303ttl::wfcTTL::ui::IWorkflowLibraryPort &libraryPort,
                                     david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort,
                                     david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                                     david303ttl::wfcTTL::ui::MainPanel &panel)
    : model_(model), view_(view), libraryPort_(libraryPort), importPort_(importPort), runtimePort_(runtimePort),
      panel_(panel)
{
}

void LibraryController::initialize()
{
    initializeCollections();
    view_.addCycleButton().onClick = [this]() { handleAddCycle(); };
    view_.removeCycleButton().onClick = [this]() { handleRemoveCycle(); };
    view_.moveUpButton().onClick = [this]() { handleMoveUp(); };
    view_.moveDownButton().onClick = [this]() { handleMoveDown(); };
    view_.swapEndsButton().onClick = [this]() { handleSwapEnds(); };
    view_.librarySortButton().onClick = [this]() { handleSortLibrary(); };
    view_.chainSortButton().onClick = [this]() { handleSortChain(); };
    view_.saveCyclesButton().onClick = [this]() { panel_.runSaveCyclesOperation(); };
    view_.sendToExportButton().onClick = [this]() { handleSendToExport(); };
    view_.undoButton().onClick = [this]() { handleUndo(); };
    view_.redoButton().onClick = [this]() { handleRedo(); };
    view_.previewButton().onClick = [this]() { handlePreview(); };
    view_.saveMetadataButton().onClick = [this]() { handleSaveMetadata(); };
    view_.bulkRenameButton().onClick = [this]() {
        std::vector<std::string> keys;
        const auto rows = view_.libraryCyclesList().getSelectedRows();
        const auto &stableKeys = panel_.libraryCycleStableKeysData();
        for (int i = 0; i < rows.size(); ++i)
        {
            const auto row = rows[i];
            if (row >= 0 && static_cast<size_t>(row) < stableKeys.size() &&
                WorkflowChainManager::isLibraryChainRef(stableKeys[static_cast<size_t>(row)]))
                keys.push_back(stableKeys[static_cast<size_t>(row)]);
        }
        static_cast<void>(panel_.renameLibraryCycles(keys, view_.displayNameEditor().getText().trim().toStdString()));
        panel_.refreshView();
    };
    view_.saveFilterPresetButton().onClick = [this]() { handleSaveFilterPreset(); };
    view_.applyFilterPresetButton().onClick = [this]() { handleApplyFilterPreset(); };
    view_.deleteFilterPresetButton().onClick = [this]() { handleDeleteFilterPreset(); };

    view_.librarySortModeBox().clear(juce::dontSendNotification);
    view_.chainSortModeBox().clear(juce::dontSendNotification);
    for (const auto &choice : kLibrarySortModeChoices)
    {
        view_.librarySortModeBox().addItem(choice.label, choice.itemId);
    }
    for (const auto &choice : kLibrarySortModeChoices)
    {
        if (choice.mode == ChainSortMode::SourceAscending || choice.mode == ChainSortMode::SourceDescending)
        {
            continue;
        }
        view_.chainSortModeBox().addItem(choice.label, choice.itemId);
    }

    view_.librarySortModeBox().onChange = [this]() {
        if (const auto mode = sortModeFromItemId(view_.librarySortModeBox().getSelectedId()); mode.has_value())
        {
            model_.setSelectedLibrarySortMode(*mode);
            panel_.refreshView();
        }
    };

    view_.chainSortModeBox().onChange = [this]() {
        if (const auto mode = sortModeFromItemId(view_.chainSortModeBox().getSelectedId()); mode.has_value())
        {
            model_.setSelectedChainSortMode(*mode);
            panel_.refreshView();
        }
    };

    const auto updateFilters = [this]() {
        auto filters = model_.filters();
        filters.query = view_.searchEditor().getText().toStdString();
        filters.tag = view_.tagFilterEditor().getText().trim().toStdString();
        filters.f0Range = view_.f0FilterEditor().getText().trim().toStdString();
        filters.centroidRange = view_.centroidFilterEditor().getText().trim().toStdString();
        filters.rmsRange = view_.rmsFilterEditor().getText().trim().toStdString();
        model_.setFilters(filters);
        panel_.refreshView();
    };
    view_.searchEditor().onTextChange = updateFilters;
    view_.tagFilterEditor().onTextChange = updateFilters;
    view_.f0FilterEditor().onTextChange = updateFilters;
    view_.centroidFilterEditor().onTextChange = updateFilters;
    view_.rmsFilterEditor().onTextChange = updateFilters;

    view_.filterPresetBox().onChange = [this]() { refreshSelectedMetadataEditors(); };

    refreshView();
}

void LibraryController::refreshView()
{
    refreshCollections();
    view_.librarySortModeBox().setSelectedId(sortModeItemId(model_.selectedLibrarySortMode()), juce::dontSendNotification);
    view_.chainSortModeBox().setSelectedId(sortModeItemId(model_.selectedChainSortMode()), juce::dontSendNotification);
    if (!view_.searchEditor().hasKeyboardFocus(true))
    {
        view_.searchEditor().setText(model_.searchQuery(), juce::dontSendNotification);
    }
    const auto syncEditor = [](juce::TextEditor &editor, const std::string &text) {
        if (!editor.hasKeyboardFocus(true)) editor.setText(juce::String::fromUTF8(text.c_str()), juce::dontSendNotification);
    };
    syncEditor(view_.tagFilterEditor(), model_.filters().tag);
    syncEditor(view_.f0FilterEditor(), model_.filters().f0Range);
    syncEditor(view_.centroidFilterEditor(), model_.filters().centroidRange);
    syncEditor(view_.rmsFilterEditor(), model_.filters().rmsRange);
    refreshFilterPresetChoices();
    refreshSelectedMetadataEditors();
}

int LibraryController::sortModeItemId(const ChainSortMode mode) noexcept
{
    for (const auto &choice : kLibrarySortModeChoices)
    {
        if (choice.mode == mode)
        {
            return choice.itemId;
        }
    }
    return kLibrarySortModeChoices.front().itemId;
}

std::optional<ChainSortMode> LibraryController::sortModeFromItemId(const int itemId) noexcept
{
    for (const auto &choice : kLibrarySortModeChoices)
    {
        if (choice.itemId == itemId)
        {
            return choice.mode;
        }
    }
    return std::nullopt;
}

void LibraryController::handleAddCycle()
{
    const auto &chainRefs = panel_.libraryCycleStableKeysData();
    const auto selectedRows = view_.libraryCyclesList().getSelectedRows();
    if (selectedRows.size() > 0)
    {
        for (int selectedIndex = 0; selectedIndex < selectedRows.size(); ++selectedIndex)
        {
            const auto libraryRow = selectedRows[selectedIndex];
            if (libraryRow < david303ttl::wfcTTL::ui::constants::kListFirstRow ||
                static_cast<size_t>(libraryRow) >= chainRefs.size())
            {
                continue;
            }

            if (selectedIndex == david303ttl::wfcTTL::ui::constants::kListFirstRow)
            {
                panel_.selectFocusedCycleFromLibraryRow(libraryRow);
            }
            static_cast<void>(libraryPort_.addCycleToChain(chainRefs[static_cast<size_t>(libraryRow)]));
        }
    }
    else if (!chainRefs.empty())
    {
        view_.libraryCyclesList().selectRow(kDefaultLibraryCycleRow);
        panel_.selectFocusedCycleFromLibraryRow(kDefaultLibraryCycleRow);
        static_cast<void>(libraryPort_.addCycleToChain(chainRefs[static_cast<size_t>(kDefaultLibraryCycleRow)]));
    }
    panel_.refreshView();
}

void LibraryController::handleRemoveCycle()
{
    const auto rows = view_.chainList().getSelectedRows();
    std::vector<size_t> indices;
    for (int i = 0; i < rows.size(); ++i)
    {
        indices.push_back(static_cast<size_t>(rows[i]));
    }
    if (!indices.empty())
    {
        static_cast<void>(libraryPort_.deleteChainIndices(indices));
        panel_.refreshView();
    }
}

void LibraryController::handleMoveUp()
{
    const auto index = panel_.selectedChainIndex();
    if (index > david303ttl::wfcTTL::ui::constants::kListFirstRow)
    {
        static_cast<void>(libraryPort_.moveChainIndex(static_cast<size_t>(index),
                                                   static_cast<size_t>(index - david303ttl::wfcTTL::ui::constants::kListRowStep)));
        panel_.refreshView();
        view_.chainList().selectRow(index - david303ttl::wfcTTL::ui::constants::kListRowStep);
    }
}

void LibraryController::handleMoveDown()
{
    const auto index = panel_.selectedChainIndex();
    if (index > david303ttl::wfcTTL::ui::constants::kListNoSelection &&
        index + david303ttl::wfcTTL::ui::constants::kListRowStep < static_cast<int>(libraryPort_.chainCycleIds().size()))
    {
        static_cast<void>(libraryPort_.moveChainIndex(static_cast<size_t>(index),
                                                   static_cast<size_t>(index + david303ttl::wfcTTL::ui::constants::kListRowStep)));
        panel_.refreshView();
        view_.chainList().selectRow(index + david303ttl::wfcTTL::ui::constants::kListRowStep);
    }
}

void LibraryController::handleSwapEnds()
{
    if (libraryPort_.chainCycleIds().size() >= 2)
    {
        static_cast<void>(libraryPort_.swapChainIndices(david303ttl::wfcTTL::ui::constants::kChainFirstIndex,
                                                        libraryPort_.chainCycleIds().size() - 1));
        panel_.refreshView();
    }
}

void LibraryController::handleSortLibrary()
{
    panel_.selectedLibrarySortModeState() = model_.selectedLibrarySortMode();
    panel_.refreshView();
}

void LibraryController::handleSortChain()
{
    panel_.selectedChainSortModeState() = model_.selectedChainSortMode();
    static_cast<void>(libraryPort_.sortChain(panel_.selectedChainSortModeState(), panel_.buildChainSortFeatureMap()));
    panel_.refreshView();
}

void LibraryController::handleSendToExport()
{
    if (libraryPort_.chainCycleIds().empty())
        handleAddCycle();
    if (libraryPort_.chainCycleIds().empty())
    {
        panel_.refreshView();
        return;
    }
    static_cast<void>(importPort_.selectTab(WorkflowTab::ChainExport));
    panel_.refreshView();
}

void LibraryController::handleUndo()
{
    panel_.applyWorkflowHistory(false);
}

void LibraryController::handleRedo()
{
    panel_.applyWorkflowHistory(true);
}

void LibraryController::handlePreview()
{
    if (runtimePort_.preview().active)
    {
        panel_.stopPreviewPlayback();
        runtimePort_.stopPreview();
    }
    else
    {
        if (panel_.startPreviewPlayback())
        {
            static_cast<void>(runtimePort_.startPreview());
        }
    }
    panel_.refreshView();
}

void LibraryController::handleSaveMetadata()
{
    const auto stableKey = selectedStableCycleKey();
    if (!stableKey.has_value() || !WorkflowChainManager::isLibraryChainRef(*stableKey))
    {
        return;
    }

    if (panel_.saveLibraryCycleMetadata(*stableKey, view_.displayNameEditor().getText().toStdString(),
                                        parseCsvTags(view_.tagsEditor().getText().toStdString())))
    {
        panel_.refreshView();
    }
}

void LibraryController::handleSaveFilterPreset()
{
    const auto presetName = view_.presetNameEditor().getText().toStdString();
    if (presetName.empty())
    {
        return;
    }
    auto &presets = panel_.libraryFilterPresetsData();
    const auto existing = std::find_if(presets.begin(), presets.end(), [&presetName](const auto &preset) {
        return preset.name == presetName;
    });
    if (existing != presets.end())
    {
        *existing = model_.filters();
        existing->name = presetName;
    }
    else
    {
        auto preset = model_.filters();
        preset.name = presetName;
        presets.push_back(std::move(preset));
    }
    panel_.persistUserSettings(true);
    refreshFilterPresetChoices();
    panel_.refreshView();
}

void LibraryController::handleApplyFilterPreset()
{
    const auto preset = selectedFilterPreset();
    if (!preset.has_value())
    {
        return;
    }
    model_.setFilters(*preset);
    panel_.refreshView();
}

void LibraryController::handleDeleteFilterPreset()
{
    const auto preset = selectedFilterPreset();
    if (!preset.has_value())
    {
        return;
    }
    std::erase_if(panel_.libraryFilterPresetsData(),
                  [&preset](const auto &candidate) { return candidate.name == preset->name; });
    panel_.persistUserSettings(true);
    refreshFilterPresetChoices();
    panel_.refreshView();
}

std::optional<pipeline::LibraryFilterPreset> LibraryController::selectedFilterPreset() const
{
    const auto presetNameIt = filterPresetNameById_.find(view_.filterPresetBox().getSelectedId());
    if (presetNameIt == filterPresetNameById_.end())
    {
        return std::nullopt;
    }
    for (const auto &preset : panel_.libraryFilterPresetsData())
    {
        if (preset.name == presetNameIt->second)
        {
            return preset;
        }
    }
    return std::nullopt;
}

void LibraryController::refreshSelectedMetadataEditors()
{
    const auto stableKey = selectedStableCycleKey();
    if (!stableKey.has_value() || !panel_.hasLibraryIndexState())
    {
        return;
    }
    const auto *entry = pipeline::findLibraryEntry(panel_.libraryIndexData(), *stableKey);
    const auto displayName = entry != nullptr ? entry->displayName : std::string{};
    const auto tags = entry != nullptr ? joinTags(entry->tags) : std::string{};

    if (!view_.displayNameEditor().hasKeyboardFocus(true))
    {
        view_.displayNameEditor().setText(displayName, juce::dontSendNotification);
    }
    if (!view_.tagsEditor().hasKeyboardFocus(true))
    {
        view_.tagsEditor().setText(tags, juce::dontSendNotification);
    }
}

void LibraryController::refreshFilterPresetChoices()
{
    const auto selectedName = [this]() -> std::string {
        const auto found = filterPresetNameById_.find(view_.filterPresetBox().getSelectedId());
        return found != filterPresetNameById_.end() ? found->second : std::string{};
    }();
    view_.filterPresetBox().clear(juce::dontSendNotification);
    filterPresetNameById_.clear();
    int itemId = kFilterPresetItemIdBase;
    for (const auto &preset : panel_.libraryFilterPresetsData())
    {
        view_.filterPresetBox().addItem(preset.name, itemId);
        filterPresetNameById_[itemId] = preset.name;
        if (preset.name == selectedName)
        {
            view_.filterPresetBox().setSelectedId(itemId, juce::dontSendNotification);
        }
        ++itemId;
    }
    if (!filterPresetNameById_.empty() && view_.filterPresetBox().getSelectedId() == 0)
    {
        view_.filterPresetBox().setSelectedId(filterPresetNameById_.begin()->first, juce::dontSendNotification);
    }
}

std::optional<std::string> LibraryController::selectedStableCycleKey() const
{
    const auto selectedRow = view_.libraryCyclesList().getSelectedRow();
    if (selectedRow < david303ttl::wfcTTL::ui::constants::kListFirstRow)
    {
        return std::nullopt;
    }
    const auto row = static_cast<size_t>(selectedRow);
    if (row >= panel_.libraryCycleStableKeysData().size())
    {
        return std::nullopt;
    }
    return panel_.libraryCycleStableKeysData()[row];
}

}
