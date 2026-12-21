// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "core/json.h"

#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

#include "core/app_version.h"

namespace david303ttl::wfcTTL::core::json {

namespace {

constexpr char kNotJsonObjectMessage[] = "The file is not a JSON object. Recreate it with the current version of wfcTTL.";
constexpr size_t kRangeElementCount = 2U;
constexpr size_t kFloatTextCapacity = 32U;

[[nodiscard]] juce::Identifier identifier(const std::string_view key)
{
    return juce::Identifier(juce::String::fromUTF8(key.data(), static_cast<int>(key.size())));
}

[[nodiscard]] bool isNumber(const juce::var &value)
{
    return (value.isInt() || value.isInt64() || value.isDouble()) && std::isfinite(static_cast<double>(value));
}

[[nodiscard]] const std::string &schemaMessage()
{
    static const std::string message = std::string("Expected schema_version \"") + kAppVersion +
                                       "\". Recreate this file with the current version of wfcTTL.";
    return message;
}

}

std::string writeDocument(const juce::var &root)
{
    auto document = makeObject();
    const auto versionKey = identifier(kSchemaVersionKey);
    document.getDynamicObject()->setProperty(versionKey, text(kAppVersion));
    if (const auto *object = root.getDynamicObject())
    {
        for (const auto &property : object->getProperties())
        {
            if (property.name != versionKey)
            {
                document.getDynamicObject()->setProperty(property.name, property.value);
            }
        }
    }
    return juce::JSON::toString(document, juce::JSON::FormatOptions{}).toStdString() + "\n";
}

Result<juce::var> parseDocument(const std::string_view text)
{
    juce::var parsed;
    const auto parse =
        juce::JSON::parse(juce::String::fromUTF8(text.data(), static_cast<int>(text.size())), parsed);
    if (parse.failed() || parsed.getDynamicObject() == nullptr)
    {
        return Error{ErrorCode::UnsupportedFormat, kNotJsonObjectMessage};
    }
    const auto &version = parsed.getDynamicObject()->getProperty(identifier(kSchemaVersionKey));
    if (!version.isString() || version.toString().toStdString() != kAppVersion)
    {
        return Error{ErrorCode::UnsupportedFormat, schemaMessage().c_str()};
    }
    return parsed;
}

std::string toCompactText(const juce::var &value)
{
    return juce::JSON::toString(value, juce::JSON::FormatOptions{}.withSpacing(juce::JSON::Spacing::none))
        .toStdString();
}

juce::var makeObject()
{
    return juce::var(new juce::DynamicObject());
}

void set(juce::var &object, const std::string_view key, juce::var value)
{
    object.getDynamicObject()->setProperty(identifier(key), std::move(value));
}

juce::var number(const float value)
{
    if (!std::isfinite(value))
    {
        return {};
    }
    std::array<char, kFloatTextCapacity> buffer{};
    const auto written = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (written.ec != std::errc{})
    {
        return {};
    }
    double widened = 0.0;
    const auto parsed = std::from_chars(buffer.data(), written.ptr, widened);
    if (parsed.ec != std::errc{} || parsed.ptr != written.ptr)
    {
        return {};
    }
    return widened;
}

juce::var text(const std::string_view value)
{
    return juce::String::fromUTF8(value.data(), static_cast<int>(value.size()));
}

juce::var array(std::vector<juce::var> values)
{
    juce::Array<juce::var> items;
    items.ensureStorageAllocated(static_cast<int>(values.size()));
    for (auto &value : values)
    {
        items.add(std::move(value));
    }
    return items;
}

Reader::Reader(const juce::var &object) : Reader(object, {}, std::make_shared<std::string>()) {}

Reader::Reader(juce::var object, std::string path, std::shared_ptr<std::string> error)
    : object_(std::move(object)), path_(std::move(path)), error_(std::move(error))
{
}

bool Reader::isNull(const std::string_view key) const
{
    const auto *value = member(key, "a value or null");
    return value != nullptr && value->isVoid();
}

Reader Reader::object(const std::string_view key) const
{
    const auto *value = member(key, "an object");
    if (value != nullptr && value->getDynamicObject() == nullptr)
    {
        fail(key, "an object");
    }
    return Reader(failed() ? makeObject() : *value, pathOf(key), error_);
}

std::vector<Reader> Reader::objects(const std::string_view key) const
{
    std::vector<Reader> readers;
    const auto *value = member(key, "an array of objects");
    if (value == nullptr)
    {
        return readers;
    }
    if (!value->isArray())
    {
        fail(key, "an array of objects");
        return readers;
    }
    const auto &items = *value->getArray();
    for (int index = 0; index < items.size(); ++index)
    {
        const auto itemPath = pathOf(key) + "[" + std::to_string(index) + "]";
        if (items[index].getDynamicObject() == nullptr)
        {
            *error_ = "'" + itemPath + "' must be an object";
            readers.clear();
            return readers;
        }
        readers.push_back(Reader(items[index], itemPath, error_));
    }
    return readers;
}

std::string Reader::text(const std::string_view key) const
{
    const auto *value = member(key, "a string");
    if (value == nullptr || !value->isString())
    {
        fail(key, "a string");
        return {};
    }
    return value->toString().toStdString();
}

std::vector<std::string> Reader::texts(const std::string_view key) const
{
    std::vector<std::string> result;
    const auto *value = member(key, "an array of strings");
    if (value == nullptr)
    {
        return result;
    }
    if (!value->isArray())
    {
        fail(key, "an array of strings");
        return result;
    }
    for (const auto &item : *value->getArray())
    {
        if (!item.isString())
        {
            fail(key, "an array of strings");
            return {};
        }
        result.push_back(item.toString().toStdString());
    }
    return result;
}

bool Reader::boolean(const std::string_view key) const
{
    const auto *value = member(key, "true or false");
    if (value == nullptr || !value->isBool())
    {
        fail(key, "true or false");
        return false;
    }
    return static_cast<bool>(*value);
}

int Reader::integer(const std::string_view key) const
{
    const auto wide = integer64(key);
    if (wide < std::numeric_limits<int>::min() || wide > std::numeric_limits<int>::max())
    {
        fail(key, "a 32-bit integer");
        return 0;
    }
    return static_cast<int>(wide);
}

std::int64_t Reader::integer64(const std::string_view key) const
{
    const auto *value = member(key, "an integer");
    if (value == nullptr || !(value->isInt() || value->isInt64()))
    {
        fail(key, "an integer");
        return 0;
    }
    return static_cast<std::int64_t>(static_cast<juce::int64>(*value));
}

float Reader::number(const std::string_view key) const
{
    return static_cast<float>(real(key));
}

double Reader::real(const std::string_view key) const
{
    const auto *value = member(key, "a number");
    if (value == nullptr || !isNumber(*value))
    {
        fail(key, "a number");
        return 0.0;
    }
    return static_cast<double>(*value);
}

std::optional<float> Reader::numberOrNull(const std::string_view key) const
{
    const auto *value = member(key, "a number or null");
    if (value == nullptr || value->isVoid())
    {
        return std::nullopt;
    }
    if (!isNumber(*value))
    {
        fail(key, "a number or null");
        return std::nullopt;
    }
    return static_cast<float>(static_cast<double>(*value));
}

std::optional<std::pair<float, float>> Reader::rangeOrNull(const std::string_view key) const
{
    const auto *value = member(key, "a two-number array or null");
    if (value == nullptr || value->isVoid())
    {
        return std::nullopt;
    }
    const auto *items = value->getArray();
    if (items == nullptr || static_cast<size_t>(items->size()) != kRangeElementCount || !isNumber((*items)[0]) ||
        !isNumber((*items)[1]))
    {
        fail(key, "a two-number array or null");
        return std::nullopt;
    }
    return std::make_pair(static_cast<float>(static_cast<double>((*items)[0])),
                          static_cast<float>(static_cast<double>((*items)[1])));
}

bool Reader::failed() const noexcept
{
    return !error_->empty();
}

const std::string &Reader::error() const noexcept
{
    return *error_;
}

const juce::var *Reader::member(const std::string_view key, const char *expected) const
{
    if (failed())
    {
        return nullptr;
    }
    const auto *object = object_.getDynamicObject();
    const auto *value = object != nullptr ? object->getProperties().getVarPointer(identifier(key)) : nullptr;
    if (value == nullptr)
    {
        *error_ = "'" + pathOf(key) + "' is missing; expected " + expected;
    }
    return value;
}

void Reader::fail(const std::string_view key, const char *expected) const
{
    if (!failed())
    {
        *error_ = "'" + pathOf(key) + "' must be " + expected;
    }
}

std::string Reader::pathOf(const std::string_view key) const
{
    return path_.empty() ? std::string(key) : path_ + "." + std::string(key);
}

}
