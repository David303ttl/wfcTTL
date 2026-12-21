// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_CONTROLLER_H
#define DAVID303TTL_WFCTTL_UI_TABS_LIBRARY_LIBRARY_CONTROLLER_H

#include <map>
#include <set>
#include <juce_gui_basics/juce_gui_basics.h>
#include "pipeline/library/collections.h"
#include <optional>
#include <string>

#include "pipeline/settings.h"
#include "ui/workflow_chain_types.h"
#include "ui/workflow_ports/workflow_import_port.h"
#include "ui/workflow_ports/workflow_library_port.h"
#include "ui/workflow_ports/workflow_runtime_port.h"

namespace david303ttl::wfcTTL::ui {
struct MainPanel;
}

namespace david303ttl::wfcTTL::ui::tabs {

class LibraryModel;
class LibraryView;

class LibraryController : private juce::ListBoxModel
{
public:
    LibraryController(LibraryModel &model, LibraryView &view,
                      david303ttl::wfcTTL::ui::IWorkflowLibraryPort &libraryPort,
                      david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort,
                      david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort,
                      david303ttl::wfcTTL::ui::MainPanel &panel);

    ~LibraryController() override;
    void initialize();
    void resetCollections();
    void showSavedCollection(const std::string &groupId);
    bool showingDetection() const;
    bool includes(const std::string &groupId) const;
    void filterPool(std::vector<const pipeline::LibraryIndexEntry *> &entries);
    void toggleCollection(int row);

    void refreshView();

private:
    struct Collection
    {
        std::string id;
        std::string name;
        int count{};
    };
    void initializeCollections();
    void refreshCollections();
    void renameCollection();
    void finishRename();
    std::optional<juce::String> savedNameDraft_;
    void deleteCollection();
    void invalidateMatches();
    int getNumRows() override { return static_cast<int>(collections_.size()); }
    void paintListBoxItem(int, juce::Graphics &, int, int, bool) override;
    void listBoxItemClicked(int row, const juce::MouseEvent &) override { toggleCollection(row); }
    void returnKeyPressed(int row) override { toggleCollection(row); }
    juce::String getTooltipForRow(int row) override;

    std::vector<Collection> collections_;
    std::set<std::string> checked_;
    std::optional<std::string> selectedId_;
    bool current_{};
    bool pending_{};
    float limit_{-1.0f};
    std::vector<std::string> pool_;
    pipeline::library::CollectionMatches matches_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    juce::ThreadPool workers_{1};

    static int sortModeItemId(ChainSortMode mode) noexcept;
    static std::optional<ChainSortMode> sortModeFromItemId(int itemId) noexcept;

    void handleAddCycle();
    void handleRemoveCycle();
    void handleMoveUp();
    void handleMoveDown();
    void handleSwapEnds();
    void handleSortLibrary();
    void handleSortChain();
    void handleSendToExport();
    void handleUndo();
    void handleRedo();
    void handlePreview();
    void handleSaveMetadata();
    void handleSaveFilterPreset();
    void handleApplyFilterPreset();
    void handleDeleteFilterPreset();
    void refreshSelectedMetadataEditors();
    void refreshFilterPresetChoices();
    [[nodiscard]] std::optional<std::string> selectedStableCycleKey() const;
    [[nodiscard]] std::optional<pipeline::LibraryFilterPreset> selectedFilterPreset() const;

    LibraryModel &model_;
    LibraryView &view_;
    david303ttl::wfcTTL::ui::IWorkflowLibraryPort &libraryPort_;
    david303ttl::wfcTTL::ui::IWorkflowImportPort &importPort_;
    david303ttl::wfcTTL::ui::IWorkflowRuntimePort &runtimePort_;
    david303ttl::wfcTTL::ui::MainPanel &panel_;
    std::map<int, std::string> filterPresetNameById_;
};

}

#endif
