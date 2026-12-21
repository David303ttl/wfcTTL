// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/tabs/export/export_model.h"

namespace david303ttl::wfcTTL::ui::tabs {

bool ExportModel::hasExportDirectory() const noexcept
{
    return hasExportDirectory_;
}

void ExportModel::setHasExportDirectory(const bool hasDirectory) noexcept
{
    hasExportDirectory_ = hasDirectory;
}

}
