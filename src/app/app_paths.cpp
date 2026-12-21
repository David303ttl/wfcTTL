// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "app/app_paths.h"

#include <juce_core/juce_core.h>

namespace david303ttl::wfcTTL::app {
namespace {
constexpr wchar_t kVendorFolderName[] = L"David303ttl";
constexpr wchar_t kProductFolderName[] = L"wfcTTL";
}

std::filesystem::path documentsDataRoot()
{
    const auto documents = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    return std::filesystem::path(documents.getFullPathName().toWideCharPointer()) / kVendorFolderName /
           kProductFolderName;
}

}
