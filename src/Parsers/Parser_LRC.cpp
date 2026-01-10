#include "DreamLyricParser/Parsers/Parser_LRC.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <vector>
#include <cmath>

// 引入 Lexy 头文件
#include <lexy/action/parse.hpp>
#include <lexy/callback.hpp>
#include <lexy/dsl.hpp>
#include <lexy/input/string_input.hpp>
#include <lexy/callback/container.hpp>

namespace dream_lyric_parser::parser
{
    // 将 Lexy 的语法定义放在匿名命名空间中，避免污染全局
#include <lexy/callback/container.hpp> // [重要] 必须引入这个以使用 lexy::as_list

    namespace
    {
        namespace dsl = lexy::dsl;

        struct RawTag
        {
            std::string key;
            std::string value;
        };

        struct RawLineItem
        {
            std::vector<FTimeSpan> timestamps;
            std::string text;
        };

        struct RawLrcResult
        {
            std::vector<RawTag> tags;
            std::vector<RawLineItem> lines;
        };

        constexpr auto non_eol_char = dsl::code_point - dsl::lit_c<'\r'> - dsl::lit_c<'\n'>;
        constexpr auto recovery_token = dsl::lit_c<'\n'>;

        // --- TimeRule (保持不变) ---
        struct TimeRule
        {
            static constexpr auto rule = []
            {
                auto number = dsl::integer<int>(dsl::digits<>);
                auto time_part = number + dsl::lit_c<':'> + number;
                auto decimal_part = dsl::opt((dsl::period | dsl::colon) >> number);
                return dsl::square_bracketed(time_part + decimal_part);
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

        // [修复点 1]: 新增 TimestampListRule
        // 作用：将多个 TimeRule 的结果“收集”成一个 std::vector<FTimeSpan>
        struct TimestampListRule
        {
            // 匹配列表
            static constexpr auto rule = dsl::list(dsl::p<TimeRule>);

            // [关键]: 使用 as_list 将零散的 TimeRule 结果聚合为 vector
            static constexpr auto value = lexy::as_list<std::vector<FTimeSpan>>;
        };

        // --- TagRule (保持不变) ---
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

        // --- LineRule ---
        struct LineRule
        {
            static constexpr auto rule = []
            {
                // [修复点 2]: 使用 dsl::p<TimestampListRule> 而不是直接写 dsl::list
                // 这样产生的第一个数据项就是 std::vector<FTimeSpan> 了
                auto timestamps = dsl::p<TimestampListRule>;

                auto content = dsl::capture(dsl::token(dsl::while_(non_eol_char)));
                return timestamps + content;
            }();

            // 现在的参数类型匹配了：(vector, capture)
            static constexpr auto value = lexy::callback<RawLineItem>(
                [](std::vector<FTimeSpan>&& ts, auto text)
                {
                    std::string str_text(text.begin(), text.end());
                    return RawLineItem{std::move(ts), utils::Trim(str_text)};
                });
        };

        // --- LrcDoc ---
        struct LrcDoc
        {
            static constexpr auto rule = []
            {
                auto is_line = dsl::peek(dsl::lit_c<'['> >> dsl::digit<>);
                auto item = (is_line >> dsl::p<LineRule>) | dsl::p<TagRule>;
                return dsl::terminator(dsl::eof).list(
                    dsl::try_(item, dsl::until(recovery_token))
                );
            }();

            static constexpr auto value = lexy::fold_inplace<RawLrcResult>(
                [] { return RawLrcResult{}; },
                [](RawLrcResult& res, RawTag&& tag) { res.tags.push_back(std::move(tag)); },
                [](RawLrcResult& res, RawLineItem&& line) { res.lines.push_back(std::move(line)); }
            );
        };
    }

    // =========================================================
    // 类实现
    // =========================================================

    Parser_LRC::Parser_LRC() = default;
    Parser_LRC::~Parser_LRC() = default;

    bool Parser_LRC::CanParse(const FLyricString& content) const
    {
        // 快速启发式检查：是否包含方括号和时间分隔符
        return content.find("[") != std::string::npos &&
            (content.find(":") != std::string::npos || content.find(".") != std::string::npos);
    }

    FParsedLyric Parser_LRC::Parse(const FLyricString& content, const FParserOptions& options) const
    {
        FParsedLyric result;

        // 1. 执行 Lexy 解析
        auto input = lexy::string_input<lexy::utf8_encoding>(content);
        // 使用 noop 错误处理，意味着遇到错误静默跳过该行
        auto parse_result = lexy::parse<LrcDoc>(input, lexy::noop);

        if (!parse_result.has_value())
        {
            return result;
        }

        RawLrcResult raw = parse_result.value();

        // 2. 处理元数据 (Metadata) 和 Offset
        int64_t offset_ms = 0;

        for (const auto& tag : raw.tags)
        {
            std::string key = tag.key;
            std::string val = utils::Trim(tag.value);

            // 转换为小写以便不区分大小写比较
            std::transform(key.begin(), key.end(), key.begin(), ::tolower);

            if (key == "offset")
            {
                try
                {
                    offset_ms = std::stoll(val);
                }
                catch (...)
                {
                }
            }
            else
            {
                // 其他标签直接存入 metadata
                result.metadata.Set(tag.key, val);
            }
        }

        // 3. 展开时间戳 (Flatten)
        // 将 [00:01][00:10]Text 拆分成两个独立的条目
        struct FlattenedLine
        {
            FTimeSpan time;
            std::string text;
        };
        std::vector<FlattenedLine> flat_lines;
        flat_lines.reserve(raw.lines.size());

        for (const auto& line : raw.lines)
        {
            // 跳过空内容的行（除非你需要保留纯音乐占位符，视需求而定）
            if (line.text.empty()) continue;

            for (const auto& ts : line.timestamps)
            {
                flat_lines.push_back({ts, line.text});
            }
        }

        // 4. 按时间排序
        std::ranges::sort(flat_lines.begin(), flat_lines.end(),
                          [](const FlattenedLine& a, const FlattenedLine& b)
                          {
                              return a.time < b.time;
                          });

        // 5. 应用 Offset 偏移量
        if (offset_ms != 0)
        {
            FTimeSpan offset_span = FTimeSpan::FromTotalMilliseconds(std::abs(offset_ms));
            for (auto& line : flat_lines)
            {
                if (offset_ms > 0) line.time += offset_span; // 注意：LRC offset 正值通常意味着歌词整体推后
                else line.time -= offset_span;
            }
        }

        // 6. 分组逻辑 (Grouping)
        // 将相同时间的行合并到同一个 Group 中 (用于处理原文+翻译)
        if (flat_lines.empty()) return result;

        FLyricGroup current_group;
        current_group.timestamp = flat_lines[0].time;

        const auto& rules = options.grouping.sequence; // 获取用户配置的 Role 顺序
        size_t rule_idx = 0;

        for (size_t i = 0; i < flat_lines.size(); ++i)
        {
            const auto& item = flat_lines[i];

            // 如果时间戳变了，说明上一组结束了
            if (item.time != current_group.timestamp)
            {
                result.groups.push_back(std::move(current_group));

                // 重置新的组
                current_group = FLyricGroup();
                current_group.timestamp = item.time;
                rule_idx = 0;
            }

            // 决定当前行的角色 (Role)
            // 如果规则序列是 [Lyric, Translation]
            // 第一行 -> Lyric, 第二行 -> Translation, 第三行 -> Fallback
            FLyricTextRole role = options.grouping.fallback;
            if (rule_idx < rules.size())
            {
                role = rules[rule_idx];
            }

            // 构建 Line 对象
            FLyricLine line_obj;
            line_obj.text = item.text;
            line_obj.role = role;

            // 构建 Word 对象 (LRC 只有行级时间，所以整个句子算一个 Word)
            FLyricWord word_obj;
            word_obj.text = item.text;
            word_obj.start_time = FTimeSpan(0, 0, 0, 0); // 相对时间
            word_obj.role = role;
            line_obj.words.push_back(std::move(word_obj));

            current_group.AddLine(std::move(line_obj));

            // 推进规则索引
            rule_idx++;
        }

        // 添加最后一组
        if (!current_group.GetLines().empty())
        {
            result.groups.push_back(std::move(current_group));
        }

        return result;
    }
}
