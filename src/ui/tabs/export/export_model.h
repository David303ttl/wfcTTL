// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_MODEL_H
#define DAVID303TTL_WFCTTL_UI_TABS_EXPORT_EXPORT_MODEL_H

namespace david303ttl::wfcTTL::ui::tabs {

class ExportModel {
public:
    ExportModel() = default;
    ~ExportModel() = default;

    [[nodiscard]] bool hasExportDirectory() const noexcept;
    void setHasExportDirectory(bool hasDirectory) noexcept;

private:
    bool hasExportDirectory_{false};
};

}

#endif
