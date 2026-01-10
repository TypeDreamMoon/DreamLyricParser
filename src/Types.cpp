// DreamLyricParser - Common lyric data structures Implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Types.hpp"

#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <tuple>
#include <utility>

namespace dream_lyric_parser
{
    // =========================================================
    // FTimeSpan Implementation
    // =========================================================

    FTimeSpan::FTimeSpan(int h, int m, int s, int ms) noexcept
        : hours(h), minutes(m), seconds(s), milliseconds(ms)
    {
    }

    int64_t FTimeSpan::ToTotalMilliseconds() const noexcept
    {
        return static_cast<int64_t>(hours) * 3600000 +
               static_cast<int64_t>(minutes) * 60000 +
               static_cast<int64_t>(seconds) * 1000 +
               milliseconds;
    }

    FTimeSpan FTimeSpan::FromTotalMilliseconds(int64_t total_ms) noexcept
    {
        // 简单的数学转换，不涉及复杂的归一化逻辑，纯粹的单位换算
        // 归一化逻辑在 Normalize() 中处理
        int64_t remaining = total_ms;

        int h = static_cast<int>(remaining / 3600000);
        remaining %= 3600000;

        int m = static_cast<int>(remaining / 60000);
        remaining %= 60000;

        int s = static_cast<int>(remaining / 1000);
        remaining %= 1000;

        int ms = static_cast<int>(remaining);

        return FTimeSpan(h, m, s, ms);
    }

    FTimeSpan FTimeSpan::Parse(const std::string& text)
    {
        // 简单的解析实现，支持 hh:mm:ss.xxx 或 mm:ss.xxx
        // 实际项目中建议使用更健壮的 Parser_Lrc 中的正则逻辑
        int h = 0, m = 0, s = 0, ms = 0;

        if (text.find(':') != std::string::npos)
        {
            // 尝试 sscanf，简单快捷
            // 格式 1: mm:ss.xxx
            if (std::sscanf(text.c_str(), "%d:%d.%d", &m, &s, &ms) >= 2)
            {
                return FTimeSpan(0, m, s, ms);
            }
            // 格式 2: hh:mm:ss.xxx
            if (std::sscanf(text.c_str(), "%d:%d:%d.%d", &h, &m, &s, &ms) >= 3)
            {
                return FTimeSpan(h, m, s, ms);
            }
        }

        return FTimeSpan();
    }

    std::string FTimeSpan::ToString(bool include_hours, int fractional_digits) const
    {
        std::ostringstream oss;
        oss << std::setfill('0');

        if (include_hours || hours > 0)
        {
            oss << std::setw(2) << hours << ":";
        }

        oss << std::setw(2) << minutes << ":"
            << std::setw(2) << seconds;

        if (fractional_digits > 0)
        {
            oss << ".";
            // 处理毫秒的显示位数
            if (fractional_digits == 1) oss << std::setw(1) << (milliseconds / 100);
            else if (fractional_digits == 2) oss << std::setw(2) << (milliseconds / 10);
            else oss << std::setw(3) << milliseconds;
        }

        return oss.str();
    }

    FTimeSpan& FTimeSpan::Normalize() noexcept
    {
        // 处理毫秒溢出
        if (milliseconds >= 1000 || milliseconds <= -1000)
        {
            seconds += milliseconds / 1000;
            milliseconds %= 1000;
        }
        if (milliseconds < 0 && (seconds > 0 || minutes > 0 || hours > 0)) {
             milliseconds += 1000;
             seconds--;
        }

        // 处理秒溢出
        if (seconds >= 60 || seconds <= -60)
        {
            minutes += seconds / 60;
            seconds %= 60;
        }
        if (seconds < 0 && (minutes > 0 || hours > 0)) {
            seconds += 60;
            minutes--;
        }

        // 处理分溢出
        if (minutes >= 60 || minutes <= -60)
        {
            hours += minutes / 60;
            minutes %= 60;
        }
        if (minutes < 0 && hours > 0) {
            minutes += 60;
            hours--;
        }

        return *this;
    }

    FTimeSpan FTimeSpan::Normalized() const noexcept
    {
        FTimeSpan copy = *this;
        return copy.Normalize();
    }

    FTimeSpan FTimeSpan::operator+(const FTimeSpan& other) const noexcept
    {
        return FTimeSpan(hours + other.hours, minutes + other.minutes, seconds + other.seconds, milliseconds + other.milliseconds).Normalized();
    }

    FTimeSpan FTimeSpan::operator-(const FTimeSpan& other) const noexcept
    {
        return FromTotalMilliseconds(ToTotalMilliseconds() - other.ToTotalMilliseconds());
    }

    FTimeSpan& FTimeSpan::operator+=(const FTimeSpan& other) noexcept
    {
        *this = *this + other;
        return *this;
    }

    FTimeSpan& FTimeSpan::operator-=(const FTimeSpan& other) noexcept
    {
        *this = *this - other;
        return *this;
    }

    bool FTimeSpan::operator==(const FTimeSpan& other) const noexcept
    {
        return std::tie(hours, minutes, seconds, milliseconds) ==
               std::tie(other.hours, other.minutes, other.seconds, other.milliseconds);
    }

    bool FTimeSpan::operator<(const FTimeSpan& other) const noexcept
    {
        return std::tie(hours, minutes, seconds, milliseconds) <
               std::tie(other.hours, other.minutes, other.seconds, other.milliseconds);
    }

    // =========================================================
    // FMetadata Implementation
    // =========================================================

    // 这里显式定义 Big 5，强制代码生成在 DLL 内部
    FMetadata::FMetadata() = default;
    FMetadata::~FMetadata() = default;
    FMetadata::FMetadata(const FMetadata&) = default;
    FMetadata& FMetadata::operator=(const FMetadata&) = default;
    FMetadata::FMetadata(FMetadata&&) noexcept = default;
    FMetadata& FMetadata::operator=(FMetadata&&) noexcept = default;

    void FMetadata::Set(std::string key, std::string value)
    {
        items[std::move(key)] = std::move(value);
    }

    std::optional<std::string> FMetadata::Get(const std::string& key) const
    {
        auto it = items.find(key);
        if (it != items.end())
        {
            return it->second;
        }
        return std::nullopt;
    }

    // =========================================================
    // FLyricWord Implementation
    // =========================================================

    FLyricWord::FLyricWord() = default;
    FLyricWord::~FLyricWord() = default;
    FLyricWord::FLyricWord(const FLyricWord&) = default;
    FLyricWord& FLyricWord::operator=(const FLyricWord&) = default;
    FLyricWord::FLyricWord(FLyricWord&&) noexcept = default;
    FLyricWord& FLyricWord::operator=(FLyricWord&&) noexcept = default;

    // =========================================================
    // FLyricLine Implementation
    // =========================================================

    FLyricLine::FLyricLine() = default;
    FLyricLine::~FLyricLine() = default;
    FLyricLine::FLyricLine(const FLyricLine&) = default;
    FLyricLine& FLyricLine::operator=(const FLyricLine&) = default;
    FLyricLine::FLyricLine(FLyricLine&&) noexcept = default;
    FLyricLine& FLyricLine::operator=(FLyricLine&&) noexcept = default;

    // =========================================================
    // FLyricGroup Implementation
    // =========================================================

    FLyricGroup::FLyricGroup() = default;
    FLyricGroup::~FLyricGroup() = default;
    FLyricGroup::FLyricGroup(const FLyricGroup&) = default;
    FLyricGroup& FLyricGroup::operator=(const FLyricGroup&) = default;
    FLyricGroup::FLyricGroup(FLyricGroup&&) noexcept = default;
    FLyricGroup& FLyricGroup::operator=(FLyricGroup&&) noexcept = default;

    void FLyricGroup::AddLine(FLyricLine line)
    {
        // 自动更新组的 Flags，这样 UI 可以快速知道这组歌词包含什么（比如是否有翻译）
        flags |= ToFlags(line.role);
        lines.push_back(std::move(line));
    }

    const std::vector<FLyricLine>& FLyricGroup::GetLines() const
    {
        return lines;
    }

    // =========================================================
    // FParsedLyric Implementation
    // =========================================================

    FParsedLyric::FParsedLyric() = default;
    FParsedLyric::~FParsedLyric() = default;
    FParsedLyric::FParsedLyric(const FParsedLyric&) = default;
    FParsedLyric& FParsedLyric::operator=(const FParsedLyric&) = default;
    FParsedLyric::FParsedLyric(FParsedLyric&&) noexcept = default;
    FParsedLyric& FParsedLyric::operator=(FParsedLyric&&) noexcept = default;

    // =========================================================
    // FGroupingRule Implementation
    // =========================================================

    FGroupingRule::FGroupingRule() = default;
    FGroupingRule::~FGroupingRule() = default;
    FGroupingRule::FGroupingRule(const FGroupingRule&) = default;
    FGroupingRule& FGroupingRule::operator=(const FGroupingRule&) = default;
    FGroupingRule::FGroupingRule(FGroupingRule&&) noexcept = default;
    FGroupingRule& FGroupingRule::operator=(FGroupingRule&&) noexcept = default;

    FGroupingRule FGroupingRule::Default()
    {
        FGroupingRule rule;
        // 默认匹配顺序：原文 -> 翻译 -> 罗马音
        // 这是一个启发式规则，用于在合并多行歌词时推断每一行的角色
        rule.sequence = {
            FLyricTextRole::Lyric,
            FLyricTextRole::Translation,
            FLyricTextRole::Romanization
        };
        rule.fallback = FLyricTextRole::Translation; // 超过3行都当翻译
        return rule;
    }

    // =========================================================
    // FParserOptions Implementation
    // =========================================================

    FParserOptions::FParserOptions()
        : grouping(FGroupingRule::Default())
    {
    }

    FParserOptions::~FParserOptions() = default;
    FParserOptions::FParserOptions(const FParserOptions&) = default;
    FParserOptions& FParserOptions::operator=(const FParserOptions&) = default;
    FParserOptions::FParserOptions(FParserOptions&&) noexcept = default;
    FParserOptions& FParserOptions::operator=(FParserOptions&&) noexcept = default;

}