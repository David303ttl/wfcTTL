// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_UI_HELPERS_LABEL_FORMATTER_H
#define DAVID303TTL_WFCTTL_UI_HELPERS_LABEL_FORMATTER_H

#include <optional>
#include <string>
#include <utility>

#include "core/enum_mapping.h"
#include "detection/detector.h"
#include "export/packager.h"
#include "selection/selector.h"
#include "ui/runtime_settings.h"
#include "ui/workflow_types.h"

namespace david303ttl::wfcTTL::ui::helpers {

struct LabelFormatter
{
    enum class LabelStyle
    {
        Snapshot,
        Display,
    };

    [[nodiscard]] static std::string workflowTabLabel(WorkflowTab tab);
    [[nodiscard]] static std::string detectionModeLabel(detection::Mode mode);
    [[nodiscard]] static std::string detectionModeChooserHint(detection::Mode mode);
    [[nodiscard]] static std::string buildModeGuidance(const detection::DetectionResult &detectionResult);
    [[nodiscard]] static std::string buildDetectionTelemetry(const detection::Telemetry &telemetry);

    [[nodiscard]] static std::string workerOperationLabel(WorkerOperation operation);


    template <typename Enum>
    [[nodiscard]] static std::string enumLabel(Enum value, LabelStyle style);

private:
    [[nodiscard]] static constexpr core::enum_mapping::StringStyle toCoreStringStyle(LabelStyle style) noexcept;
};

}

constexpr david303ttl::wfcTTL::core::enum_mapping::StringStyle
david303ttl::wfcTTL::ui::helpers::LabelFormatter::toCoreStringStyle(const LabelStyle style) noexcept
{
    switch (style)
    {
    case LabelStyle::Snapshot:
        return david303ttl::wfcTTL::core::enum_mapping::StringStyle::SnapshotSnakeCase;
    case LabelStyle::Display:
        return david303ttl::wfcTTL::core::enum_mapping::StringStyle::DisplayLabel;
    default:
        return david303ttl::wfcTTL::core::enum_mapping::StringStyle::SnapshotSnakeCase;
    }
}

template <typename Enum>
std::string david303ttl::wfcTTL::ui::helpers::LabelFormatter::enumLabel(const Enum value, const LabelStyle style)
{
    return std::string(core::enum_mapping::toString(value, toCoreStringStyle(style)));
}

#endif
