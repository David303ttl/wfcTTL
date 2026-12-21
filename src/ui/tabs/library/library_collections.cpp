// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/library/library_controller.h"

#include <algorithm>
#include <utility>

#include "core/storage_utils.h"
#include "ui/helpers/path_helpers.h"
#include "ui/main-panel.h"
#include "ui/tabs/library/library_view.h"
#include "ui/tabs/library/library_model.h"

namespace david303ttl::wfcTTL::ui::tabs {
namespace {
constexpr int kAll = 1;
constexpr int kUnique = 2;

bool inChain(const WorkflowModel &workflow, const std::string &group)
{
    return std::ranges::any_of(workflow.chainCycleIds(), [&](const auto &key) { return key.starts_with(group + "/"); });
}
}

LibraryController::~LibraryController()
{
    view_.collections.setModel(nullptr);
    invalidateMatches();
}

void LibraryController::initializeCollections()
{
    view_.collections.setModel(this);
    view_.allSaved.onClick = [this] {
        resetCollections();
        panel_.refreshView();
    };
    view_.current.onClick = [this] {
        resetCollections();
        current_ = true;
        panel_.refreshView();
    };
    view_.resultMode.onChange = [this] {
        panel_.refreshView();
    };
    view_.similarity.onValueChange = [this] {
        if (view_.resultMode.getSelectedId() == kAll)
            view_.resultMode.setSelectedId(kUnique, juce::dontSendNotification);
        if (!view_.similarity.isMouseButtonDown())
        {
            panel_.refreshView();
        }
    };
    view_.similarity.onDragEnd = [this] {
        panel_.refreshView();
    };
    view_.renameCollection.onClick = [this] { renameCollection(); };
    view_.deleteCollection.onClick = [this] {
        if (savedNameDraft_)
        {
            finishRename();
            panel_.refreshView();
        }
        else
            deleteCollection();
    };
    view_.collectionName.onReturnKey = [this] {
        if (savedNameDraft_ && view_.renameCollection.isEnabled())
            renameCollection();
    };
    view_.collectionName.onEscapeKey = [this] {
        if (savedNameDraft_)
        {
            finishRename();
            panel_.refreshView();
        }
    };
    view_.collectionName.onTextChange = [this] { refreshCollections(); };
    view_.saveView.onClick = [this] { panel_.runSaveCyclesOperation(true); };
    view_.grid.isSelected = [this](int row) { return view_.libraryCyclesList().isRowSelected(row); };
    view_.grid.cellTooltip = [this](int row) {
        const auto &rows = panel_.libraryCycleRows;
        return row >= 0 && static_cast<size_t>(row) < rows.size() ? juce::String(rows[row]) : juce::String{};
    };
    view_.grid.onCycleSelected = [this](int row) {
        auto &list = view_.libraryCyclesList();
        const auto mods = juce::ModifierKeys::getCurrentModifiers();
        const auto anchor = list.getSelectedRow();
        if (mods.isShiftDown() && anchor >= 0)
            list.selectRangeOfRows(anchor, row, true);
        else if (mods.isCommandDown() && list.isRowSelected(row))
            list.deselectRow(row);
        else
            list.selectRow(row, true, !mods.isCommandDown());
    };
}

void LibraryController::invalidateMatches()
{
    if (cancel_)
        cancel_->store(true);
    cancel_.reset();
    matches_ = {};
    pool_.clear();
    pending_ = false;
    limit_ = -1.0f;
}

void LibraryController::finishRename()
{
    if (!savedNameDraft_)
        return;
    view_.collectionName.setText(*savedNameDraft_, juce::dontSendNotification);
    savedNameDraft_.reset();
}

void LibraryController::resetCollections()
{
    finishRename();
    current_ = false;
    checked_.clear();
    selectedId_.reset();
    invalidateMatches();
}

void LibraryController::showSavedCollection(const std::string &groupId)
{
    resetCollections();
    checked_.insert(groupId);
    selectedId_ = groupId;
    model_.setFilters({});
    view_.collectionName.clear();
    view_.resultMode.setSelectedId(kAll, juce::dontSendNotification);
}

bool LibraryController::showingDetection() const
{
    return (current_ || !panel_.hasLibraryIndexState()) && !panel_.workflowModel().availableCycleIds().empty();
}

bool LibraryController::includes(const std::string &groupId) const
{
    return checked_.empty() || checked_.contains(groupId);
}

void LibraryController::toggleCollection(const int row)
{
    if (row < 0 || static_cast<size_t>(row) >= collections_.size())
        return;
    finishRename();
    current_ = false;
    const auto &id = collections_[row].id;
    selectedId_ = id;
    if (!checked_.erase(id))
        checked_.insert(id);
    panel_.refreshView();
}

juce::String LibraryController::getTooltipForRow(int row)
{
    if (row < 0 || static_cast<size_t>(row) >= collections_.size())
        return {};
    return collections_[row].name + "  [" + collections_[row].id + "]";
}

void LibraryController::paintListBoxItem(int row, juce::Graphics &g, int width, int height, bool selected)
{
    if (row < 0 || static_cast<size_t>(row) >= collections_.size())
        return;
    const auto &item = collections_[row];
    const auto checked = checked_.contains(item.id);
    if (checked || selected)
        g.fillAll(view_.collections.findColour(juce::ListBox::textColourId).withAlpha(checked ? 0.16f : 0.06f));
    g.setColour(view_.collections.findColour(juce::ListBox::textColourId));
    g.drawRect(5, (height - 12) / 2, 12, 12);
    if (checked)
        g.fillRect(8, (height - 6) / 2, 6, 6);
    g.drawText(juce::String(item.name), 24, 0, width - 80, height, juce::Justification::centredLeft, true);
    g.drawText(juce::String(item.count), width - 54, 0, 48, height, juce::Justification::centredRight);
}

void LibraryController::filterPool(std::vector<const pipeline::LibraryIndexEntry *> &entries)
{
    const auto mode = view_.resultMode.getSelectedId();
    if (mode == kAll)
    {
        if (pending_)
            invalidateMatches();
        return;
    }
    const auto limit = static_cast<float>(view_.similarity.getValue());
    std::vector<std::string> keys;
    keys.reserve(entries.size());
    for (const auto *entry : entries)
        keys.push_back(entry->stableCycleKey);
    if (keys != pool_ || limit != limit_)
    {
        invalidateMatches();
        pool_ = std::move(keys);
        limit_ = limit;
        if (!entries.empty())
        {
            pending_ = true;
            cancel_ = std::make_shared<std::atomic<bool>>(false);
            std::vector<pipeline::LibraryIndexEntry> snapshot;
            snapshot.reserve(entries.size());
            for (const auto *entry : entries)
                snapshot.push_back(*entry);
            workers_.addJob([safe = juce::Component::SafePointer<MainPanel>(&panel_), token = cancel_,
                             snapshot = std::move(snapshot), limit]() mutable {
                const auto cancelled = [token] { return token->load(); };
                if (cancelled())
                    return;
                auto result = pipeline::library::classifyCollections(snapshot, limit, cancelled);
                if (cancelled())
                    return;
                juce::MessageManager::callAsync([safe, token, result = std::move(result)]() mutable {
                    if (token->load() || !safe || !safe->libraryController_)
                        return;
                    auto &controller = *safe->libraryController_;
                    controller.matches_ = std::move(result);
                    controller.pending_ = false;
                    safe->refreshView();
                });
            });
        }
    }
    const auto &visible = mode == kUnique ? matches_.unique : matches_.rejected;
    std::erase_if(entries, [&](const auto *entry) { return !visible.contains(entry->stableCycleKey); });
}

void LibraryController::refreshCollections()
{
    const auto &index = panel_.libraryIndexData();
    collections_.clear();
    for (const auto &entry : index.entries)
    {
        if (collections_.empty() || collections_.back().id != entry.groupId)
            collections_.push_back({entry.groupId, entry.collectionName, 0});
        ++collections_.back().count;
    }
    const auto selectedRow = std::ranges::find(collections_, selectedId_.value_or(std::string{}), &Collection::id);
    if (selectedRow == collections_.end())
        selectedId_.reset();
    const auto selectedIndex = static_cast<int>(std::distance(collections_.begin(), selectedRow));
    view_.collections.updateContent();
    if (selectedId_.has_value())
        view_.collections.selectRow(selectedIndex, false, true);
    else
        view_.collections.deselectAllRows();
    view_.collections.repaint();
    const auto idle = panel_.workflowModel().runtimeState() == RuntimeState::Idle;
    const auto current = showingDetection();
    const auto filtered = !current && view_.resultMode.getSelectedId() != kAll;
    const auto named = view_.collectionName.getText().trim().isNotEmpty();
    const auto selected = selectedId_.has_value();
    view_.collectionName.setEnabled(idle);
    view_.current.setEnabled(idle && !panel_.workflowModel().availableCycleIds().empty());
    view_.current.setToggleState(current, juce::dontSendNotification);
    view_.allSaved.setToggleState(!current && checked_.empty(), juce::dontSendNotification);
    view_.allSaved.setEnabled(idle && panel_.hasLibraryIndexState());
    view_.collections.setEnabled(idle);
    view_.resultMode.setEnabled(idle && !current);
    view_.similarity.setEnabled(idle && !current);
    const auto editing = savedNameDraft_.has_value();
    view_.renameCollection.setButtonText(editing ? "Apply" : "Rename");
    view_.renameCollection.setEnabled(idle && selected && (!editing || named));
    view_.deleteCollection.setButtonText(editing ? "Cancel" : "Delete");
    view_.saveCyclesButton().setEnabled(idle && !editing && panel_.currentAnalysisCache() != nullptr &&
                                        !panel_.workflowModel().availableCycleIds().empty());
    view_.deleteCollection.setEnabled(idle && selected);
    const auto &keys = panel_.libraryCycleStableKeysData();
    view_.saveMetadataButton().setEnabled(idle && !current && view_.libraryCyclesList().getNumSelectedRows() == 1);
    view_.bulkRenameButton().setEnabled(idle && !current && view_.libraryCyclesList().getNumSelectedRows() > 0);
    view_.saveView.setEnabled(idle && !editing && !current && !pending_ && named && !keys.empty());
    juce::String counts;
    if (filtered && pending_)
        counts = "Comparing " + juce::String(static_cast<int>(pool_.size())) + " cycles...";
    else if (filtered)
    {
        counts = juce::String(static_cast<int>(pool_.size())) + " matched   |   " +
                 juce::String(static_cast<int>(matches_.unique.size())) + " unique   |   " +
                 juce::String(static_cast<int>(matches_.rejected.size())) + " rejected";
        if (matches_.unreadable)
            counts += "   |   " + juce::String(static_cast<int>(matches_.unreadable)) + " unreadable";
    }
    else
        counts = juce::String(static_cast<int>(keys.size())) + (current ? " detected cycles" : " saved cycles");
    view_.counts.setText(counts, juce::dontSendNotification);
    std::vector<std::string> labels;
    labels.reserve(keys.size());
    for (const auto &key : keys)
    {
        const auto *entry = current ? nullptr : pipeline::findLibraryEntry(index, key);
        if (!entry)
            labels.push_back(key);
        else if (!entry->displayName.empty())
            labels.push_back(entry->displayName);
        else
            labels.push_back(entry->collectionName + " " + std::to_string(entry->cycleId));
    }
    view_.grid.setCycles(labels);
    view_.grid.setSelectedCycleIndex(view_.libraryCyclesList().getSelectedRow());
    view_.grid.refreshSelection();
}

void LibraryController::renameCollection()
{
    if (!selectedId_ || panel_.workflowModel().runtimeState() != RuntimeState::Idle)
        return;
    auto &editor = view_.collectionName;
    if (!savedNameDraft_)
    {
        const auto item = std::ranges::find(collections_, *selectedId_, &Collection::id);
        if (item == collections_.end())
            return;
        savedNameDraft_ = editor.getText();
        editor.setText(item->name, juce::dontSendNotification);
        refreshCollections();
        if (editor.isShowing())
            editor.grabKeyboardFocus();
        editor.selectAll();
        return;
    }
    const auto name = editor.getText().trim().toStdString();
    if (name.empty())
        return;
    auto &index = panel_.libraryIndexData();
    const auto id = *selectedId_;
    const auto saved = pipeline::library::renameCollection(index.root, id, name);
    if (!saved)
    {
        view_.counts.setText(saved.error().message, juce::dontSendNotification);
        return;
    }
    pipeline::applyCycleTable(index, id, saved.value());
    finishRename();
    panel_.refreshView();
}

void LibraryController::deleteCollection()
{
    if (!selectedId_)
        return;
    const auto id = *selectedId_;
    if (inChain(panel_.workflowModel(), id))
    {
        view_.counts.setText("Remove this collection's cycles from the chain first.", juce::dontSendNotification);
        return;
    }
    const auto root = panel_.libraryFolder();
    const auto directory = root / core::storage::pathFromUtf8(id);
    const auto table = pipeline::library::readCycleTable(directory);
    if (!table)
        return;
    std::set<std::filesystem::path> expected{pipeline::library::kCycleTableFileName};
    for (const auto &row : table.value().rows)
        expected.insert(pipeline::library::cycleWavFileName(row.id));
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
    {
        if (!expected.contains(it->path().filename()) || !it->is_regular_file(error))
        {
            view_.counts.setText("Folder contains other files. Delete cancelled.", juce::dontSendNotification);
            return;
        }
    }
    if (error || std::filesystem::is_symlink(directory, error) || error)
    {
        view_.counts.setText("Cannot verify collection folder.", juce::dontSendNotification);
        return;
    }
    juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon, "Delete collection",
        "Delete " + juce::String(table.value().collectionName) + " and its " +
            juce::String(static_cast<int>(table.value().rows.size())) + " cycles? This may be permanent if the Recycle Bin is unavailable.",
        "Delete", "Cancel", &panel_, juce::ModalCallbackFunction::create(
        [safe = juce::Component::SafePointer<MainPanel>(&panel_), root, id, directory](int answer) {
            if (!answer || !safe || safe->libraryFolder() != root || safe->workflowModel().runtimeState() != RuntimeState::Idle ||
                inChain(safe->workflowModel(), id))
                return;
            const auto group = helpers::juceFileFromPath(directory);
            if (!group.moveToTrash())
            {
                safe->libraryView().counts.setText("Could not remove collection.", juce::dontSendNotification);
                return;
            }
            safe->refreshLibraryIndexData();
            safe->refreshView();
        }));
}

}
