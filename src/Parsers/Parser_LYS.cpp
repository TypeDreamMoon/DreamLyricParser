#include "DreamLyricParser/Parsers/Parser_LYS.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <vector>
#include <string>

// Lexy Headers
#include <lexy/action/parse.hpp>
#include <lexy/callback.hpp>
#include <lexy/dsl.hpp>
#include <lexy/input/string_input.hpp>
#include <lexy/callback/container.hpp> // 必须引入，用于 as_list

namespace dream_lyric_parser::parser
{
    namespace
    {
        namespace dsl = lexy::dsl;

        // =========================================================
        // 基础定义
        // =========================================================

        struct RawTag
        {
            std::string key;
            std::string value;
        };

        struct RawSyllable
        {
            int start_ms;
            int duration_ms;
            std::string text;
        };

        struct RawLineItem
        {
            std::vector<RawSyllable> syllables;
        };

        struct RawLysResult
        {
            std::vector<RawTag> tags;
            std::vector<RawLineItem> lines;
        };

        constexpr auto recovery_token = dsl::lit_c<'\n'>;

        // Syllable 文本内容：直到遇到下一个 '[' 或者 换行符
        // 修复: 必须显式排除 \r 和 \n
        constexpr auto syllable_text_char = dsl::code_point - dsl::lit_c<'['> - dsl::lit_c<'\r'> - dsl::lit_c<'\n'>;

        // =========================================================
        // 规则定义
        // =========================================================

        // --- Tag: [key:value] ---
        struct TagRule
        {
            static constexpr auto rule = []
            {
                auto key = dsl::capture(dsl::token(dsl::while_(dsl::ascii::alpha)));
                auto val_content = dsl::token(dsl::while_(dsl::code_point - dsl::lit_c<']'>));
                auto val = dsl::capture(val_content);
                return dsl::square_bracketed(key + dsl::colon + val);
            }();

            static constexpr auto value = lexy::callback<RawTag>(
                [](auto key, auto val)
                {
                    return RawTag{std::string(key.begin(), key.end()), std::string(val.begin(), val.end())};
                });
        };

        // --- Syllable Time: [start, duration] ---
        struct SyllableTimeRule
        {
            static constexpr auto rule = []
            {
                auto start = dsl::integer<int>(dsl::digits<>);
                auto sep = dsl::comma;
                auto duration = dsl::integer<int>(dsl::digits<>);
                return dsl::square_bracketed(start + sep + duration);
            }();

            static constexpr auto value = lexy::construct<std::pair<int, int>>;
        };

        // --- Syllable: [time]Text ---
        struct SyllableRule
        {
            static constexpr auto rule = []
            {
                auto time = dsl::p<SyllableTimeRule>;
                auto content = dsl::capture(dsl::token(dsl::while_(syllable_text_char)));
                return time + content;
            }();

            static constexpr auto value = lexy::callback<RawSyllable>(
                [](std::pair<int, int> time, auto text)
                {
                    return RawSyllable{
                        time.first,
                        time.second,
                        std::string(text.begin(), text.end())
                    };
                });
        };

        // --- List of Syllables ---
        struct SyllableListRule
        {
            // [修复点 1]: 给 list 提供分支条件
            // 错误原文: list() without a separator requires a branch condition
            // 修正: dsl::peek(dsl::lit_c<'['>) >> dsl::p<SyllableRule>
            // 含义: "如果你看到 '['，那么就解析一个 SyllableRule，否则列表结束"

            static constexpr auto rule = dsl::list(
                dsl::peek(dsl::lit_c<'['>) >> dsl::p<SyllableRule>
            );

            static constexpr auto value = lexy::as_list<std::vector<RawSyllable>>;
        };

        // --- Line ---
        struct LineRule
        {
            // 既然 SyllableListRule 已经处理了 list 逻辑，LineRule 只需要引用它
            static constexpr auto rule = dsl::p<SyllableListRule>;

            static constexpr auto value = lexy::callback<RawLineItem>(
                [](std::vector<RawSyllable>&& syls)
                {
                    return RawLineItem{std::move(syls)};
                });
        };

        // --- Document ---
        struct LysDoc
        {
            static constexpr auto rule = []
            {
                // [修复点 2]: 给 choice 的每个分支都提供条件
                // 错误原文: choice requires a branch condition

                // 条件 A: [ + 字母 (Tag)
                auto is_tag = dsl::peek(dsl::lit_c<'['> >> dsl::ascii::alpha);

                // 条件 B: [ + 数字 (Line/Syllable)
                auto is_line = dsl::peek(dsl::lit_c<'['> >> dsl::digit<>);

                // 修正后的选择逻辑
                auto item = (is_tag >> dsl::p<TagRule>)
                    | (is_line >> dsl::p<LineRule>);

                return dsl::terminator(dsl::eof).list(
                    dsl::try_(item, dsl::until(recovery_token))
                );
            }();

            static constexpr auto value = lexy::fold_inplace<RawLysResult>(
                [] { return RawLysResult{}; },
                [](RawLysResult& res, RawTag&& tag) { res.tags.push_back(std::move(tag)); },
                [](RawLysResult& res, RawLineItem&& line) { res.lines.push_back(std::move(line)); }
            );
        };
    }

    // =========================================================
    // 实现
    // =========================================================

    Parser_LYS::Parser_LYS() = default;
    Parser_LYS::~Parser_LYS() = default;

    bool Parser_LYS::CanParse(const FLyricString& content) const
    {
        // LYS 特征：通常有 [lyricify syllable...] 头，或者密集的 [digit,digit]
        // 简单检查是否包含逗号的时间戳结构 [d,d]
        if (content.find("lyricify syllable") != std::string::npos) return true;

        // 启发式：查找类似 [1000, 的结构
        // 这只是一个弱检查
        return content.find("[") != std::string::npos && content.find(",") != std::string::npos;
    }

    FParsedLyric Parser_LYS::Parse(const FLyricString& content, const FParserOptions& options) const
    {
        FParsedLyric result;

        auto input = lexy::string_input<lexy::utf8_encoding>(content);
        auto parse_result = lexy::parse<LysDoc>(input, lexy::noop);

        if (!parse_result.has_value()) return result;

        RawLysResult raw = parse_result.value();

        // 1. 处理元数据
        int64_t offset_ms = 0;
        for (const auto& tag : raw.tags)
        {
            std::string key = tag.key;
            std::string val = utils::Trim(tag.value);
            std::transform(key.begin(), key.end(), key.begin(), ::tolower);

            if (key == "offset")
            {
                try { offset_ms = std::stoll(val); }
                catch (...)
                {
                }
            }
            else
            {
                result.metadata.Set(tag.key, val);
            }
        }
        FTimeSpan offset_span = FTimeSpan::FromTotalMilliseconds(std::abs(offset_ms));

        // 2. 构建歌词组
        // LYS 格式中，每一行通常就是完整的一句歌词
        if (raw.lines.empty()) return result;

        for (const auto& raw_line : raw.lines)
        {
            if (raw_line.syllables.empty()) continue;

            // 整行文本构建
            std::string full_line_text;

            // LYS 的行时间通常定义为“第一个音节的开始时间”
            int start_ms = raw_line.syllables.front().start_ms;

            FLyricGroup group;
            group.timestamp = FTimeSpan::FromTotalMilliseconds(start_ms);

            // 应用 Offset
            if (offset_ms > 0) group.timestamp += offset_span;
            else if (offset_ms < 0) group.timestamp -= offset_span;

            FLyricLine lyric_line;
            // LYS 主要是原文 (Lyric)
            lyric_line.role = FLyricTextRole::Lyric;
            // 如果需要支持翻译，LYS 通常会有特殊的 Tag 或者并列行，这里暂按标准 LYS 处理为原文

            for (const auto& syl : raw_line.syllables)
            {
                FLyricWord word;
                word.text = syl.text; // Syllable text
                word.role = FLyricTextRole::Lyric;

                // 计算时间
                int64_t w_start = syl.start_ms;
                int64_t w_end = syl.start_ms + syl.duration_ms;

                // 转换 + Offset
                word.start_time = FTimeSpan::FromTotalMilliseconds(w_start);
                word.end_time = FTimeSpan::FromTotalMilliseconds(w_end);

                if (offset_ms > 0)
                {
                    word.start_time += offset_span;
                    if (word.end_time) word.end_time.value() += offset_span;
                }
                else if (offset_ms < 0)
                {
                    word.start_time -= offset_span;
                    if (word.end_time) word.end_time.value() -= offset_span;
                }

                lyric_line.words.push_back(std::move(word));
                full_line_text += syl.text;
            }

            lyric_line.text = utils::Trim(full_line_text);
            group.AddLine(std::move(lyric_line));

            result.groups.push_back(std::move(group));
        }

        // 3. 排序 (以防万一文件乱序)
        std::ranges::sort(result.groups.begin(), result.groups.end(),
                          [](const FLyricGroup& a, const FLyricGroup& b)
                          {
                              return a.timestamp < b.timestamp;
                          });

        return result;
    }
}
