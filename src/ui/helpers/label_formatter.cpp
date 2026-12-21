// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "ui/helpers/label_formatter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string_view>

#include "core/constants.h"

namespace david303ttl::wfcTTL::ui::helpers {
namespace {
constexpr int kPercentScale = 100;
constexpr size_t kTelemetryMethodCount = 3U;
constexpr int kConfidencePrecision = 2;
constexpr int kSpreadSamplesPrecision = 1;

[[nodiscard]] int toRoundedPercent(const float ratio) noexcept
{
    return static_cast<int>(std::round(ratio * static_cast<float>(kPercentScale)));
}
template <typename Enum, size_t N>
[[nodiscard]] std::string mapEnumLabel(const Enum value,
                                       const std::array<std::pair<Enum, const char *>, N> &entries,
                                       const char *fallback)
{
    for (const auto &entry : entries)
    {
        if (entry.first == value)
        {
            return entry.second;
        }
    }
    return fallback;
}

}

std::string LabelFormatter::workflowTabLabel(const WorkflowTab tab)
{
    static constexpr std::array labels{
        std::pair{WorkflowTab::Import, "import"},
        std::pair{WorkflowTab::DetectAnalyze, "detect"},
        std::pair{WorkflowTab::CycleLibrary, "library"},
        std::pair{WorkflowTab::ChainExport, "export"},
    };
    return mapEnumLabel(tab, labels, "import");
}

std::string LabelFormatter::detectionModeLabel(const detection::Mode mode)
{
    return enumLabel(mode, LabelStyle::Display);
}

std::string LabelFormatter::detectionModeChooserHint(const detection::Mode mode)
{
    switch (mode)
    {
    case detection::Mode::Analysis:
        return "Mode=Analysis: balanced default for general extraction.";
    case detection::Mode::ScwLibrary:
        return "Mode=SCW Library: stricter cycle-uniformity targeting reusable single-cycle sets.";
    case detection::Mode::AllScw:
        return "Mode=All SCW: broad capture of candidates from active regions.";
    }
    return "Mode=Analysis: balanced default for general extraction.";
}

std::string LabelFormatter::buildModeGuidance(const detection::DetectionResult &detectionResult)
{
    std::ostringstream stream;
    stream << "Mode: " << detectionModeLabel(detectionResult.mode);

    if (detectionResult.mode == detection::Mode::ScwLibrary)
    {
        if (detectionResult.uniformityDiagnostics.has_value())
        {
            const auto &uniform = detectionResult.uniformityDiagnostics.value();
            stream << " | Uniformity: " << (uniform.isUniform ? "PASS" : "FAIL");
            if (!uniform.isUniform)
            {
                stream << " (deviation " << toRoundedPercent(uniform.maxDeviationRatio)
                       << "%, median period " << uniform.medianPeriod << ")";
            }
        }
        else
        {
            stream << " | Uniformity diagnostics unavailable";
        }
    }

    if (detectionResult.mode == detection::Mode::AllScw)
    {
        stream << " | Regions: " << detectionResult.telemetry.regionCount;
        if (detectionResult.telemetry.maxCyclesGuardHit)
        {
            stream << " | Guard hit; truncated " << detectionResult.telemetry.cyclesTruncatedByGuard
                   << " cycles";
        }
    }

    return stream.str();
}

std::string LabelFormatter::buildDetectionTelemetry(const detection::Telemetry &telemetry)
{
    const auto clampedVoiced =
        std::clamp(telemetry.voicedFrameFraction, core::constants::kZeroFloat, core::constants::kUnityFloat);

    std::ostringstream stream;
    stream << "Voiced frames: " << toRoundedPercent(clampedVoiced) << "% | Methods: ";

    const std::array<std::pair<std::string_view, const detection::Telemetry::MethodDiagnostics *>,
                     kTelemetryMethodCount>
        methods{{
            {"ZC", &telemetry.zeroCrossing},
            {"AC", &telemetry.autocorrelation},
            {"Spectral", &telemetry.spectral},
        }};

    stream << std::fixed << std::setprecision(kConfidencePrecision);
    for (size_t index = 0U; index < methods.size(); ++index)
    {
        if (index > 0U)
        {
            stream << ", ";
        }
        const auto &[label, diag] = methods[index];
        stream << label << "(" << diag->candidateCount << " voted frames, median " << diag->estimatedPeriod
               << " smp, conf " << diag->averageConfidence;
        if (diag->degraded)
        {
            stream << ", degraded";
        }
        stream << ")";
    }

    const auto &disagreement = telemetry.disagreement;
    stream << " | Disagreement (frames): zcOnly=" << disagreement.zcOnlyCount
           << " acOnly=" << disagreement.acOnlyCount
           << " spectralOnly=" << disagreement.spectralOnlyCount
           << " anyTwo=" << disagreement.overlapAnyTwoCount
           << " all=" << disagreement.overlapAllCount
           << std::fixed << std::setprecision(kSpreadSamplesPrecision)
           << " spread=" << disagreement.meanBoundarySpreadSamples << " smp";
    return stream.str();
}

std::string LabelFormatter::workerOperationLabel(const WorkerOperation operation)
{
    static constexpr std::array labels{
        std::pair{WorkerOperation::Analyze, "analyze"},
        std::pair{WorkerOperation::Reextract, "reextract"},
        std::pair{WorkerOperation::AutoPick, "auto_pick"},
        std::pair{WorkerOperation::Repick, "repick"},
        std::pair{WorkerOperation::GenerateChainSet, "generate_chain_set"},
        std::pair{WorkerOperation::Export, "export"},
        std::pair{WorkerOperation::SaveCycles, "save_cycles"},
    };
    return mapEnumLabel(operation, labels, "analyze");
}

}
