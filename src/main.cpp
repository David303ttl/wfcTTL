// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/app_version.h"
#include "ui/main_window.h"

namespace david303ttl::wfcTTL {

class Application final : public juce::JUCEApplication
{
  public:
    const juce::String getApplicationName() override { return PRODUCT_NAME; }
    const juce::String getApplicationVersion() override { return core::kAppVersion; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void anotherInstanceStarted(const juce::String &) override
    {
        if (mainWindow_ != nullptr)
        {
            mainWindow_->setMinimised(false);
            mainWindow_->toFront(true);
        }
    }

    void initialise(const juce::String &) override
    {
        mainWindow_ = std::make_unique<ui::MainWindow>(getApplicationName());
    }

    void shutdown() override { mainWindow_.reset(); }

  private:
    std::unique_ptr<ui::MainWindow> mainWindow_;
};

}

START_JUCE_APPLICATION(david303ttl::wfcTTL::Application)
