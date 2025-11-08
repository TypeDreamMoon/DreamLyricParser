// DreamLyricParser - Types implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Types.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace dream_lyric_parser {

namespace {

std::string Trim(std::string_view text) {
    auto begin = text.begin();
    auto end = text.end();
    while (begin != end && std::isspace(static_cast<unsigned char>(*begin))) {
        ++begin;
    }
    while (begin != end && std::isspace(static_cast<unsigned char>(*(end - 1)))) {
        --end;
    }
    return std::string(begin, end);
}

[[nodiscard]] bool TryParseInteger(std::string_view token, int& value) {
    value = 0;
    if (token.empty()) {
        return false;
    }
    const char* first = token.data();
    const char* last = first + token.size();
    auto result = std::from_chars(first, last, value);
    return result.ec == std::errc() && result.ptr == last;
}

std::vector<std::string> SplitTimeComponents(std::string_view text) {
    std::vector<std::string> components;
    std::string current;
    for (char ch : text) {
        if (ch == ':' || ch == '.' || ch == ',') {
            if (!current.empty()) {
                components.emplace_back(Trim(current));
                current.clear();
            }
        } else {
            current.push_back(ch);
        }
    }
    if (!current.empty()) {
        components.emplace_back(Trim(current));
    }
    return components;
}

}  // namespace

FTimeSpan::FTimeSpan(int h, int m, int s, int ms) noexcept
    : hours(h), minutes(m), seconds(s), milliseconds(ms) {}

int64_t FTimeSpan::ToTotalMilliseconds() const noexcept {
    const int64_t hours_ms = static_cast<int64_t>(hours) * 3600000;
    const int64_t minutes_ms = static_cast<int64_t>(minutes) * 60000;
    const int64_t seconds_ms = static_cast<int64_t>(seconds) * 1000;
    return hours_ms + minutes_ms + seconds_ms + milliseconds;
}

FTimeSpan FTimeSpan::FromTotalMilliseconds(int64_t total_ms) noexcept {
    if (total_ms < 0) {
        total_ms = 0;
    }
    const int64_t hours_val = total_ms / 3600000;
    total_ms %= 3600000;
    const int64_t minutes_val = total_ms / 60000;
    total_ms %= 60000;
    const int64_t seconds_val = total_ms / 1000;
    total_ms %= 1000;
    return FTimeSpan(static_cast<int>(hours_val), static_cast<int>(minutes_val), static_cast<int>(seconds_val), static_cast<int>(total_ms));
}

FTimeSpan FTimeSpan::Parse(const std::string& text) {
    std::string trimmed = Trim(text);
    if (!trimmed.empty() && (trimmed.front() == '[' || trimmed.front() == '<' || trimmed.front() == '(' || trimmed.front() == '{')) {
        trimmed.erase(trimmed.begin());
    }
    if (!trimmed.empty() && (trimmed.back() == ']' || trimmed.back() == '>' || trimmed.back() == ')' || trimmed.back() == '}')) {
        trimmed.pop_back();
    }

    auto components = SplitTimeComponents(trimmed);
    if (components.empty() || components.size() > 4) {
        throw std::invalid_argument("Invalid time format: " + text);
    }

    std::array<int, 4> values{0, 0, 0, 0};
    const std::size_t offset = 4 - components.size();
    for (std::size_t i = 0; i < components.size(); ++i) {
        int parsed = 0;
        if (!TryParseInteger(components[i], parsed)) {
            throw std::invalid_argument("Invalid numeric component in time: " + text);
        }
        values[offset + i] = parsed;
    }

    FTimeSpan time(values[0], values[1], values[2], values[3]);
    return time.Normalized();
}

std::string FTimeSpan::ToString(bool include_hours, int fractional_digits) const {
    const FTimeSpan normalized = Normalized();
    const int display_hours = normalized.hours;
    const int display_minutes = normalized.minutes;
    const int display_seconds = normalized.seconds;
    const int display_milliseconds = normalized.milliseconds;

    std::ostringstream stream;
    stream.fill('0');

    if (include_hours || display_hours > 0) {
        stream.width(2);
        stream << display_hours << ':';
    }

    stream.width(2);
    stream << display_minutes << ':';

    stream.width(2);
    stream << display_seconds;

    const int digits = std::clamp(fractional_digits, 0, 3);
    if (digits > 0) {
        int fractional = display_milliseconds;
        if (digits == 1) {
            fractional /= 100;
        } else if (digits == 2) {
            fractional /= 10;
        }
        stream << '.';
        stream.width(digits);
        stream << fractional;
    }

    return stream.str();
}

FTimeSpan& FTimeSpan::Normalize() noexcept {
    int64_t total_ms = ToTotalMilliseconds();
    if (total_ms < 0) {
        total_ms = 0;
    }

    hours = static_cast<int>(total_ms / 3600000);
    total_ms %= 3600000;
    minutes = static_cast<int>(total_ms / 60000);
    total_ms %= 60000;
    seconds = static_cast<int>(total_ms / 1000);
    milliseconds = static_cast<int>(total_ms % 1000);
    return *this;
}

FTimeSpan FTimeSpan::Normalized() const noexcept {
    FTimeSpan copy = *this;
    return copy.Normalize();
}

FTimeSpan FTimeSpan::operator+(const FTimeSpan& other) const noexcept {
    return FromTotalMilliseconds(ToTotalMilliseconds() + other.ToTotalMilliseconds());
}

FTimeSpan FTimeSpan::operator-(const FTimeSpan& other) const noexcept {
    return FromTotalMilliseconds(ToTotalMilliseconds() - other.ToTotalMilliseconds());
}

FTimeSpan& FTimeSpan::operator+=(const FTimeSpan& other) noexcept {
    *this = *this + other;
    return *this;
}

FTimeSpan& FTimeSpan::operator-=(const FTimeSpan& other) noexcept {
    *this = *this - other;
    return *this;
}

bool FTimeSpan::operator==(const FTimeSpan& other) const noexcept {
    return ToTotalMilliseconds() == other.ToTotalMilliseconds();
}

bool FTimeSpan::operator<(const FTimeSpan& other) const noexcept {
    return ToTotalMilliseconds() < other.ToTotalMilliseconds();
}

void FMetadata::Set(std::string key, std::string value) {
    items[std::move(key)] = std::move(value);
}

std::optional<std::string> FMetadata::Get(const std::string& key) const {
    auto it = items.find(key);
    if (it != items.end()) {
        return it->second;
    }
    return std::nullopt;
}

void FLyricGroup::AddLine(FLyricLine line) {
    if (line.role == FLyricTextRole::None) {
        line.role = FLyricTextRole::Lyric;
    }
    for (auto& word : line.words) {
        if (word.role == FLyricTextRole::None) {
            word.role = line.role;
        }
    }
    flags |= ToFlags(line.role);
    lines.emplace_back(std::move(line));
}

// FGroupingRule 构造函数和赋值运算符实现
FGroupingRule::FGroupingRule() : fallback(FLyricTextRole::Lyric) {}

FGroupingRule::FGroupingRule(const FGroupingRule& other)
    : sequence(other.sequence), fallback(other.fallback) {}

FGroupingRule& FGroupingRule::operator=(const FGroupingRule& other) {
    if (this != &other) {
        sequence = other.sequence;
        fallback = other.fallback;
    }
    return *this;
}

FGroupingRule::FGroupingRule(FGroupingRule&& other) noexcept
    : sequence(std::move(other.sequence)), fallback(other.fallback) {
    other.fallback = FLyricTextRole::Lyric;
}

FGroupingRule& FGroupingRule::operator=(FGroupingRule&& other) noexcept {
    if (this != &other) {
        sequence = std::move(other.sequence);
        fallback = other.fallback;
        other.fallback = FLyricTextRole::Lyric;
    }
    return *this;
}

FGroupingRule FGroupingRule::Default() {
    FGroupingRule rule;
    rule.sequence = {FLyricTextRole::Lyric, FLyricTextRole::Translation};
    rule.fallback = FLyricTextRole::Lyric;
    return rule;
}

// FParsedLyric 构造函数和赋值运算符实现
FParsedLyric::FParsedLyric() = default;

FParsedLyric::FParsedLyric(const FParsedLyric& other)
    : metadata(other.metadata), groups(other.groups) {}

FParsedLyric& FParsedLyric::operator=(const FParsedLyric& other) {
    if (this != &other) {
        metadata = other.metadata;
        groups = other.groups;
    }
    return *this;
}

FParsedLyric::FParsedLyric(FParsedLyric&& other) noexcept
    : metadata(std::move(other.metadata)), groups(std::move(other.groups)) {}

FParsedLyric& FParsedLyric::operator=(FParsedLyric&& other) noexcept {
    if (this != &other) {
        metadata = std::move(other.metadata);
        groups = std::move(other.groups);
    }
    return *this;
}

// FParserOptions 构造函数和赋值运算符实现
FParserOptions::FParserOptions() {
    grouping = FGroupingRule::Default();
}

FParserOptions::FParserOptions(const FParserOptions& other)
    : grouping(other.grouping) {}

FParserOptions& FParserOptions::operator=(const FParserOptions& other) {
    if (this != &other) {
        grouping = other.grouping;
    }
    return *this;
}

FParserOptions::FParserOptions(FParserOptions&& other) noexcept
    : grouping(std::move(other.grouping)) {}

FParserOptions& FParserOptions::operator=(FParserOptions&& other) noexcept {
    if (this != &other) {
        grouping = std::move(other.grouping);
    }
    return *this;
}

// 显式析构函数实现，确保在 DLL 中正确释放 STL 容器
// 这对于跨 DLL 边界使用非常重要，可以避免访问违例
FMetadata::~FMetadata() = default;
FLyricWord::~FLyricWord() = default;
FLyricLine::~FLyricLine() = default;
FLyricGroup::~FLyricGroup() = default;
FParsedLyric::~FParsedLyric() = default;
FGroupingRule::~FGroupingRule() = default;

}  // namespace dream_lyric_parser


