// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_CONSTANTS_H
#define DAVID303TTL_WFCTTL_UI_CONSTANTS_H

namespace david303ttl::wfcTTL::ui::constants {

constexpr int kListNoSelection = -1;
constexpr int kListFirstRow = 0;
constexpr int kListRowStep = 1;

constexpr int kChainFirstIndex = 0;
constexpr int kSingleCycleDelta = 1;
constexpr int kInvalidFocusedCycleId = -1;

constexpr int kTabIndexImport = 0;
constexpr int kTabIndexDetectAnalyze = 1;
constexpr int kTabIndexCycleLibrary = 2;
constexpr int kTabIndexChainExport = 3;
constexpr int kTabIndexSettings = 4;

constexpr char kUnavailableFileSuffix[] = " [unavailable]";
constexpr char kInvalidCycleRowPrefix[] = "Invalid cycle id | ";
constexpr char kSingleCycleLabel[] = " cycle ";
constexpr char kMultipleCyclesLabel[] = " cycles ";

constexpr char kTargetChangeDialogTitle[] = "Confirm Target Change";
constexpr char kTargetChangeDialogApplyLabel[] = "Apply";
constexpr char kTargetChangeDialogCancelLabel[] = "Cancel";

constexpr int kFooterErrorButtonWidth = 120;
constexpr int kTopBarHeight = 40;
constexpr int kDeviceChipWidth = 300;
constexpr int kDeviceChipInset = 5;
constexpr int kFooterExitButtonWidth = 110;
constexpr size_t kListRowMaxDisplayChars = 220;
constexpr float kListSelectionHighlightAlpha = 0.55f;
constexpr float kDefaultLabelAlpha = 0.92f;
constexpr int kMainPanelOuterMargin = 2;
constexpr int kMainPanelContentInset = 2;
constexpr float kMainPanelCornerRadius = 2.0f;
constexpr float kMainPanelBorderThickness = 1.0f;
constexpr int kDetectAdvancedHelperUpdateHz = 12;

constexpr int kBoundaryEditMinSpacingSamplesMin = 1;

}

#endif
