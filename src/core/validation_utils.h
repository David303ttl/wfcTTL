// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_VALIDATION_UTILS_H
#define DAVID303TTL_WFCTTL_CORE_VALIDATION_UTILS_H

#include <string>

namespace david303ttl::wfcTTL::core {

[[nodiscard]] std::string formatValidationMessage(const std::string& field, const std::string& message);

namespace detail {

template <typename Container>
void mergeValidationContainersImpl(Container& dest, const Container& source)
{
    if constexpr (requires { typename Container::mapped_type; } &&
                  requires(Container& container,
                           const typename Container::key_type& key,
                           const typename Container::mapped_type& value) {
                      container.insert_or_assign(key, value);
                  })
    {
        for (const auto& [key, value] : source)
        {
            dest.insert_or_assign(key, value);
        }
    }
    else
    {
        dest.insert(dest.end(), source.begin(), source.end());
    }
}

}

template <typename Container>
void mergeValidationContainers(Container& dest, const Container& source)
{
    detail::mergeValidationContainersImpl(dest, source);
}

}

#endif
