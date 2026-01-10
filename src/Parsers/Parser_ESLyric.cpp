#include "DreamLyricParser/Parsers/Parser_ESLyric.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <vector>
#include <variant>

// Lexy Headers
#include <lexy/action/parse.hpp>
#include <lexy/callback.hpp>
#include <lexy/dsl.hpp>
#include <lexy/input/string_input.hpp>

namespace dream_lyric_parser::parser
{
    namespace
    {
        namespace dsl = lexy::dsl;

        // =========================================================
        // 中间数据结构
        // =========================================================

        struct RawTag
        {
            std::string key;
            std::string value;
        };

        struct RawSegment
        {
            std::optional<FTimeSpan> timestamp;
            std::string text;
        };

        struct RawLineItem
        {
            FTimeSpan line_start_time;
            std::vector<RawSegment> segments;
        };

        struct RawEslrcResult
        {
            std::vector<RawTag> tags;
            std::vector<RawLineItem> lines;
        };

        // =========================================================
        // 辅助规则
        // =========================================================

        constexpr auto inline_ws = dsl::whitespace(dsl::lit_c<' '> | dsl::lit_c<'\t'> | dsl::lit_c<'\r'>);
        constexpr auto recovery_token = dsl::lit_c<'\n'>; // 使用换行符作为错误恢复点

        // =========================================================
        // 核心解析规则
        // =========================================================

        // --- TimeBody: mm:ss.xx ---
        struct TimeBodyRule
        {
            static constexpr auto rule = []
            {
                auto number = dsl::integer<int>(dsl::digits<>);
                auto time_part = number + dsl::lit_c<':'> + number;
                auto decimal_part = dsl::opt((dsl::period | dsl::colon) >> number);
                return time_part + decimal_part;
            }();

            static constexpr auto value = lexy::callback<FTimeSpan>(
                [](int min, int sec, std::optional<int> frac)
                {
                    int ms = 0;
                    if (frac.has_value())
                    {
                        int val = frac.value();
                        if (val < 10) ms = val * 100;
                        else if (val < 100) ms = val * 10;
                        else ms = val;
                    }
                    return FTimeSpan(0, min, sec, ms);
                });
        };

        // --- [mm:ss.xx] ---
        struct BracketTimeRule
        {
            static constexpr auto rule = dsl::square_bracketed(dsl::p<TimeBodyRule>);
            static constexpr auto value = lexy::forward<FTimeSpan>;
        };

        // --- <mm:ss.xx> ---
        struct AngleTimeRule
        {
            static constexpr auto rule = dsl::angle_bracketed(dsl::p<TimeBodyRule>);
            static constexpr auto value = lexy::forward<FTimeSpan>;
        };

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

        // --- Segment ---
        struct SegmentRule
        {
            struct TextHelper
            {
                static constexpr auto rule = []
                {
                    // 文本直到遇到 '<' (时间标签) 或 换行符
                    auto non_terminator = dsl::code_point - dsl::lit_c<'<'> - dsl::lit_c<'\r'> - dsl::lit_c<'\n'>;

                    // [修复点]: 使用 dsl::while_one 而不是 dsl::while_
                    // while_ 允许匹配空字符串，这会导致 dsl::list 进入无限循环。
                    // while_one 强制至少消耗一个字符，遇到分隔符时会失败，从而让 list 正常结束。
                    return dsl::capture(dsl::token(dsl::while_one(non_terminator)));
                }();

                static constexpr auto value = lexy::callback<RawSegment>(
                    [](auto text)
                    {
                        return RawSegment{std::nullopt, std::string(text.begin(), text.end())};
                    });
            };

            struct TimeHelper
            {
                static constexpr auto rule = dsl::p<AngleTimeRule>;
                static constexpr auto value = lexy::callback<RawSegment>(
                    [](FTimeSpan ts)
                    {
                        return RawSegment{ts, ""};
                    });
            };

            static constexpr auto rule = dsl::p<TimeHelper> | dsl::p<TextHelper>;
            static constexpr auto value = lexy::forward<RawSegment>;
        };

        // [修复关键点]: 引入 SegmentListRule
        // 作用: 将 dsl::list 产生的一系列 RawSegment 收集成 std::vector
        struct SegmentListRule
        {
            static constexpr auto rule = dsl::list(dsl::p<SegmentRule>);

            // 显式指定收集到 vector 中
            static constexpr auto value = lexy::as_list<std::vector<RawSegment>>;
        };

        // --- Line ---
        struct LineRule
        {
            static constexpr auto rule = []
            {
                auto start = dsl::p<BracketTimeRule>;

                // [修复关键点]: 使用 SegmentListRule 而不是 dsl::list
                auto segments = dsl::p<SegmentListRule>;

                return start + segments;
            }();

            // 这里的 segs 现在正确接收到了 std::vector<RawSegment>
            static constexpr auto value = lexy::callback<RawLineItem>(
                [](FTimeSpan start, std::vector<RawSegment>&& segs)
                {
                    return RawLineItem{start, std::move(segs)};
                });
        };

        // --- Document ---
        struct EsLrcDoc
        {
            static constexpr auto rule = []
            {
                auto is_line = dsl::peek(dsl::lit_c<'['> >> dsl::digit<>);

                auto item = (is_line >> dsl::p<LineRule>)
                    | dsl::p<TagRule>;

                return dsl::terminator(dsl::eof).list(
                    dsl::try_(item, dsl::until(recovery_token))
                );
            }();

            static constexpr auto value = lexy::fold_inplace<RawEslrcResult>(
                [] { return RawEslrcResult{}; },
                [](RawEslrcResult& res, RawTag&& tag) { res.tags.push_back(std::move(tag)); },
                [](RawEslrcResult& res, RawLineItem&& line) { res.lines.push_back(std::move(line)); }
            );
        };
    } // namespace

    // =========================================================
    // 实现
    // =========================================================

    Parser_ESLyric::Parser_ESLyric() = default;
    Parser_ESLyric::~Parser_ESLyric() = default;

    bool Parser_ESLyric::CanParse(const FLyricString& content) const
    {
        // 简单特征：包含 [ 和 <
        return content.find("[") != std::string::npos && content.find("<") != std::string::npos;
    }

    FParsedLyric Parser_ESLyric::Parse(const FLyricString& content, const FParserOptions& options) const
    {
        FParsedLyric result;

        auto input = lexy::string_input<lexy::utf8_encoding>(content);
        auto parse_result = lexy::parse<EsLrcDoc>(input, lexy::noop);

        if (!parse_result.has_value()) return result;

        RawEslrcResult raw = parse_result.value();

        // 1. 处理 Metadata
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

        // 2. 处理 Lines 并构建 Word 级数据
        // 需要按时间排序吗？通常 ESLyric 已经是顺序的，但为了安全可以排。
        std::sort(raw.lines.begin(), raw.lines.end(), [](const auto& a, const auto& b)
        {
            return a.line_start_time < b.line_start_time;
        });

        // 3. 构建 Groups
        // ESLyric 也支持原文+翻译 (通过相同时间戳的多行实现)
        if (raw.lines.empty()) return result;

        FLyricGroup current_group;
        current_group.timestamp = raw.lines[0].line_start_time;
        if (offset_ms > 0) current_group.timestamp += offset_span;
        else if (offset_ms < 0) current_group.timestamp -= offset_span;

        const auto& rules = options.grouping.sequence;
        size_t rule_idx = 0;

        for (const auto& raw_line : raw.lines)
        {
            // 应用 offset
            FTimeSpan line_start = raw_line.line_start_time;
            if (offset_ms > 0) line_start += offset_span;
            else if (offset_ms < 0) line_start -= offset_span;

            // 分组逻辑
            if (line_start != current_group.timestamp)
            {
                result.groups.push_back(std::move(current_group));
                current_group = FLyricGroup();
                current_group.timestamp = line_start;
                rule_idx = 0;
            }

            FLyricTextRole role = options.grouping.fallback;
            if (rule_idx < rules.size()) role = rules[rule_idx];

            // --- 构建 FLyricLine (关键逻辑) ---
            FLyricLine lyric_line;
            lyric_line.role = role;

            // 当前游标时间，初始化为行开始时间
            FTimeSpan current_cursor = line_start;
            std::string full_text;

            for (const auto& seg : raw_line.segments)
            {
                if (seg.timestamp.has_value())
                {
                    // 遇到 <time> 标签：更新时间游标
                    FTimeSpan ts = seg.timestamp.value();
                    if (offset_ms > 0) ts += offset_span;
                    else if (offset_ms < 0) ts -= offset_span;

                    // 如果前面有还没闭合的 word，设置它的 end_time
                    if (!lyric_line.words.empty() && !lyric_line.words.back().end_time.has_value())
                    {
                        lyric_line.words.back().end_time = ts;
                    }

                    current_cursor = ts;
                }
                else if (!seg.text.empty())
                {
                    // 遇到文本：创建一个新 Word
                    // 去除空白？通常 ESLyric 逐字模式下，空白可能是占位符，这里简单 Trim 或保留视需求而定
                    // 这里我们保留原始空格，但如果整个 seg 都是空格，可能需要考量

                    FLyricWord word;
                    word.text = seg.text; // 不 Trim，保留字间空格
                    word.start_time = current_cursor;
                    word.role = role;
                    // end_time 暂时未知，等下一个 tag 或行结束处理

                    lyric_line.words.push_back(std::move(word));
                    full_text += seg.text;
                }
            }

            // 处理行尾：最后一个词没有 end_time
            // 策略：可以留空，或者如果有下一行，用下一行开始时间填充(但在 Parser 里很难知道下一行)
            // 通常留空 std::nullopt 表示“持续到下一事件”

            lyric_line.text = utils::Trim(full_text); // 行级文本去除首尾空格
            current_group.AddLine(std::move(lyric_line));

            rule_idx++;
        }

        if (!current_group.GetLines().empty())
        {
            result.groups.push_back(std::move(current_group));
        }

        return result;
    }
}
