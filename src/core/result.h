// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_RESULT_H
#define DAVID303TTL_WFCTTL_CORE_RESULT_H

#include <cassert>
#include <optional>
#include <utility>
#include <variant>

#include "core/error.h"

namespace david303ttl::wfcTTL::core {

template <typename T> class Result
{
  public:
    Result(const T &value) : storage_(value) {}
    Result(T &&value) : storage_(std::move(value)) {}
    Result(const Error &error) : storage_(error) {}

    [[nodiscard]] bool hasValue() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] explicit operator bool() const noexcept { return hasValue(); }

    [[nodiscard]] const T &value() const
    {
        assert(hasValue());
        return std::get<T>(storage_);
    }

    [[nodiscard]] T &value()
    {
        assert(hasValue());
        return std::get<T>(storage_);
    }

    [[nodiscard]] const Error &error() const
    {
        assert(!hasValue());
        return std::get<Error>(storage_);
    }

  private:
    std::variant<T, Error> storage_;
};

template <> class Result<void>
{
  public:
    Result() = default;
    Result(const Error &error) : error_(error) {}

    [[nodiscard]] bool hasValue() const noexcept { return !error_; }
    [[nodiscard]] explicit operator bool() const noexcept { return hasValue(); }

    [[nodiscard]] const Error &error() const
    {
        assert(error_);
        return *error_;
    }

  private:
    std::optional<Error> error_;
};

}

#endif
