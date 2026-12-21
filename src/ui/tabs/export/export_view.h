// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_VIEW_H
#define DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_VIEW_H

#include <array>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/frame_view.h"

namespace david303ttl::wfcTTL::ui::tabs {

class ExportView : public juce::Component {
public:
    ExportView();
    ~ExportView() = default;

    void resized() override;
    void setChainPlan(int chainCount, int cyclesPerChain, int chainCycleCount);
    void setFrameLengthOptions(int sampleRate);

    [[nodiscard]] juce::Label &statusLabel() noexcept;
    [[nodiscard]] juce::Label &sharedSettingsHintLabel() noexcept;
    [[nodiscard]] juce::Label &advancedTierHintLabel() noexcept;
    [[nodiscard]] juce::ComboBox &targetFrameBox() noexcept;
    [[nodiscard]] juce::ComboBox &frameLengthBox() noexcept;
    [[nodiscard]] juce::ComboBox &sampleRateBox() noexcept;
    [[nodiscard]] juce::ComboBox &resamplerPolicyBox() noexcept;
    [[nodiscard]] juce::ComboBox &ditherModeBox() noexcept;
    [[nodiscard]] juce::ComboBox &numBinsBox() noexcept;
    [[nodiscard]] juce::TextButton &resetExportButton() noexcept;
    [[nodiscard]] juce::TextButton &exportButton() noexcept;
    [[nodiscard]] juce::TextButton &previewButton() noexcept;
    [[nodiscard]] juce::Label &previewPolicyLabel() noexcept;
    [[nodiscard]] juce::TextButton &cancelButton() noexcept;
    [[nodiscard]] juce::TextButton &dismissCrashNoticeButton() noexcept;
    [[nodiscard]] juce::TextButton &openExportDirButton() noexcept;
    [[nodiscard]] juce::ToggleButton &targetLengthCyclesToggle() noexcept;
    [[nodiscard]] juce::TextEditor &cycleFilenameTemplateEditor() noexcept;
    [[nodiscard]] juce::Label &exportPathInfoLabel() noexcept;
    [[nodiscard]] juce::TextEditor &diagnosticsView() noexcept;
    [[nodiscard]] juce::TextButton &detailsToggle() noexcept;
    [[nodiscard]] FrameViewComponent &frameView() noexcept;
    [[nodiscard]] juce::Label &frameViewCaption() noexcept;
    [[nodiscard]] juce::ComboBox &chainSelector() noexcept;
    [[nodiscard]] juce::TextButton &tierBasicButton() noexcept;
    [[nodiscard]] juce::TextButton &tierAdvancedButton() noexcept;

private:
    juce::Label statusLabel_;
    juce::Label sharedSettingsHintLabel_;
    juce::Label advancedTierHintLabel_;
    juce::ComboBox targetFrameBox_;
    juce::ComboBox frameLengthBox_;
    juce::ComboBox sampleRateBox_;
    juce::ComboBox resamplerPolicyBox_;
    juce::ComboBox ditherModeBox_;
    juce::ComboBox numBinsBox_;
    juce::TextButton resetExportButton_;
    juce::TextButton exportButton_;
    juce::TextButton previewButton_;
    juce::Label previewPolicyLabel_;
    juce::TextButton cancelButton_;
    juce::TextButton dismissCrashNoticeButton_;
    juce::TextButton openExportDirButton_;
    juce::ToggleButton targetLengthCyclesToggle_;
    juce::Label cycleFilenameTemplateLabel_;
    std::array<juce::Label, 6> settingCaptions_;
    [[nodiscard]] std::array<juce::ComboBox *, 6> settingBoxes() noexcept;
    juce::TextEditor cycleFilenameTemplateEditor_;
    juce::Label exportPathInfoLabel_;
    juce::TextEditor diagnosticsView_;
    juce::TextButton detailsToggle_{"Show details"};
    FrameViewComponent frameView_;
    juce::Label frameViewCaption_;
    juce::ComboBox chainSelector_;
    juce::TextButton tierBasicButton_;
    juce::TextButton tierAdvancedButton_;
};

}

#endif
