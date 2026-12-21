// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_INDEXER_H
#define DAVID303TTL_WFCTTL_PIPELINE_LIBRARY_INDEXER_H

#include <filesystem>

#include "core/result.h"

namespace david303ttl::wfcTTL::pipeline
{

struct LibraryIndex;

class LibraryIndexer
{
  public:
    [[nodiscard]] core::Result<LibraryIndex> refresh(const std::filesystem::path &root) const;
};

}

#endif
