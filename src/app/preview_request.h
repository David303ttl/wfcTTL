// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_APP_PREVIEW_REQUEST_H
#define DAVID303TTL_WFCTTL_APP_PREVIEW_REQUEST_H

#include <cstddef>
#include <memory>
#include <vector>

#include "core/result.h"
#include "export/packager.h"

namespace david303ttl::wfcTTL::app {

struct PreviewRequest
{
    std::shared_ptr<const std::vector<float>> sourceSamples;
    size_t sourceStartSample{0};
    size_t sourceSampleCount{0};
    int sourceSampleRate{0};
    exporting::PackagingConfig preparation{};

    [[nodiscard]] bool hasSamples() const noexcept
    {
        return sourceSamples != nullptr && sourceSampleCount > 0 && sourceStartSample <= sourceSamples->size() &&
               sourceSampleCount <= sourceSamples->size() - sourceStartSample;
    }
};

[[nodiscard]] core::Result<std::vector<float>> preparePreviewAudio(const PreviewRequest &request,
                                                                   int deviceSampleRate);

}

#endif
