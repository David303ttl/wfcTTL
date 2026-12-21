// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_CORE_JSON_H
#define DAVID303TTL_WFCTTL_CORE_JSON_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <juce_core/juce_core.h>

#include "core/result.h"

namespace david303ttl::wfcTTL::core::json {

inline constexpr char kSchemaVersionKey[] = "schema_version";

[[nodiscard]] std::string writeDocument(const juce::var &root);

[[nodiscard]] Result<juce::var> parseDocument(std::string_view text);

[[nodiscard]] std::string toCompactText(const juce::var &value);

[[nodiscard]] juce::var makeObject();
void set(juce::var &object, std::string_view key, juce::var value);
[[nodiscard]] juce::var number(float value);
[[nodiscard]] juce::var text(std::string_view value);
[[nodiscard]] juce::var array(std::vector<juce::var> values);

class Reader
{
  public:
    explicit Reader(const juce::var &object);

    [[nodiscard]] bool isNull(std::string_view key) const;
    [[nodiscard]] Reader object(std::string_view key) const;
    [[nodiscard]] std::vector<Reader> objects(std::string_view key) const;

    [[nodiscard]] std::string text(std::string_view key) const;
    [[nodiscard]] std::vector<std::string> texts(std::string_view key) const;
    [[nodiscard]] bool boolean(std::string_view key) const;
    [[nodiscard]] int integer(std::string_view key) const;
    [[nodiscard]] std::int64_t integer64(std::string_view key) const;
    [[nodiscard]] float number(std::string_view key) const;
    [[nodiscard]] double real(std::string_view key) const;
    [[nodiscard]] std::optional<float> numberOrNull(std::string_view key) const;
    [[nodiscard]] std::optional<std::pair<float, float>> rangeOrNull(std::string_view key) const;

    void fail(std::string_view key, const char *expected) const;
    [[nodiscard]] bool failed() const noexcept;
    [[nodiscard]] const std::string &error() const noexcept;

  private:
    Reader(juce::var object, std::string path, std::shared_ptr<std::string> error);

    [[nodiscard]] const juce::var *member(std::string_view key, const char *expected) const;
    [[nodiscard]] std::string pathOf(std::string_view key) const;

    juce::var object_;
    std::string path_;
    std::shared_ptr<std::string> error_;
};

}

#endif
