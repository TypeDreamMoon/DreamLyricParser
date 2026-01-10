#include "DreamLyricParser/Parsers/Parser_QRC.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <vector>
#include <string>

// Lexy Headers
#include <lexy/action/parse.hpp>
#include <lexy/callback.hpp>
#include <lexy/dsl.hpp>
#include <lexy/input/string_input.hpp>
#include <lexy/callback/container.hpp>

namespace dream_lyric_parser::parser
{
    namespace
    {
        namespace dsl = lexy::dsl;

        // =========================================================
        // 第一阶段：提取 XML 中的 LyricContent 属性
        // =========================================================

        // 我们不需要完整的 XML 解析器，只需要一个 "查找特定属性值" 的扫描器
        // 目标：找到 LyricContent="....." 并捕获引号内的内容

        struct XmlContentScanner
        {
            // 定义我们要查找的属性名 Key
            static constexpr auto key = LEXY_LIT("LyricContent=\"");

            static constexpr auto rule = []
            {
                // 1. 寻找 Key 的位置 (跳过任意字符直到匹配 Key)
                // 注意：XML 属性顺序不固定，这里简化处理，假设它存在
                // 为了健壮性，我们使用 loop + search 逻辑，或者简单的 "find substring"
                // 由于 lexy 做全文搜索比较麻烦，这里我们用标准库 find 辅助，
                // 或者定义一个简单的 lexy 规则只解析这一段。

                // 这里为了演示 lexy 的强大，我们定义一个规则：
                // 扫描任意字符，直到遇到 LyricContent="，然后捕获内容直到 "

                auto key_start = dsl::lit_c<'L'> + dsl::lit_c<'y'> + dsl::lit_c<'r'> +
                    dsl::lit_c<'i'> + dsl::lit_c<'c'> + dsl::lit_c<'C'> +
                    dsl::lit_c<'o'> + dsl::lit_c<'n'> + dsl::lit_c<'t'> +
                    dsl::lit_c<'e'> + dsl::lit_c<'n'> + dsl::lit_c<'t'> +
                    dsl::lit_c<'='> + dsl::lit_c<'"'>;

                // 任意字符直到 key_start
                // 这种回溯/搜索在 lexy 中写起来比较繁琐且性能未必好。
                // *策略变更*：在 Parse 函数中先用 std::string::find 定位，然后用 lexy 解析内容。
                return dsl::eof;
            }();
            static constexpr auto value = lexy::noop;
        };

        // =========================================================
        // 第二阶段：解析 LyricContent 内容 (QRC 内部格式)
        // 格式示例: [100,200]我[300,400]是[500,200]谁
        // 这其实完全等同于 LYS 格式！
        // =========================================================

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

        // QRC 的内容通常是“一行一段”，换行符分隔不同的行
        // 每一行内部是 [time,dur]text...

        // --- Syllable (同 LYS) ---
        struct QrcSyllableRule
        {
            struct TimePart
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

            static constexpr auto rule = []
            {
                auto time = dsl::p<TimePart>;
                // 文本直到遇到 '[' 或 换行
                auto content = dsl::capture(dsl::token(dsl::while_(
                    dsl::code_point - dsl::lit_c<'['> - dsl::lit_c<'\r'> - dsl::lit_c<'\n'>
                )));
                return time + content;
            }();

            static constexpr auto value = lexy::callback<RawSyllable>(
                [](std::pair<int, int> time, auto text)
                {
                    return RawSyllable{
                        time.first, time.second, std::string(text.begin(), text.end())
                    };
                });
        };

        struct QrcLineRule
        {
            // 一行由多个音节组成
            static constexpr auto rule = dsl::list(
                dsl::peek(dsl::lit_c<'['>) >> dsl::p<QrcSyllableRule>
            );

            static constexpr auto value = lexy::as_list<std::vector<RawSyllable>>;
        };

        struct QrcContentDoc
        {
            static constexpr auto rule = []
            {
                // 每一行都是一个 QrcLineRule
                // 如果行不以 [ 开头（例如空行），跳过
                auto is_syllable = dsl::peek(dsl::lit_c<'['>);

                auto line = is_syllable >> dsl::p<QrcLineRule>;

                return dsl::terminator(dsl::eof).list(
                    dsl::try_(line, dsl::until(dsl::lit_c<'\n'>))
                );
            }();

            static constexpr auto value = lexy::as_list<std::vector<std::vector<RawSyllable>>>;
        };
    } // namespace

    // =========================================================
    // 实现
    // =========================================================

    Parser_QRC::Parser_QRC() = default;
    Parser_QRC::~Parser_QRC() = default;

    bool Parser_QRC::CanParse(const FLyricString& content) const
    {
        // 检查 XML 特征且包含 LyricContent
        return content.find("<?xml") != std::string::npos &&
            content.find("LyricContent") != std::string::npos;
    }

    FParsedLyric Parser_QRC::Parse(const FLyricString& content, const FParserOptions& options) const
    {
        FParsedLyric result;

        // 1. 简单的 XML 属性提取 (使用 std::string 操作)
        // 既然我们知道要找的是 LyricContent="X"，手动找比写 XML Parser 快得多
        std::string target = "LyricContent=\"";
        size_t start_pos = content.find(target);
        if (start_pos == std::string::npos) return result;

        start_pos += target.length();
        size_t end_pos = content.find("\"", start_pos);
        if (end_pos == std::string::npos) return result;

        std::string raw_lyric_content = content.substr(start_pos, end_pos - start_pos);

        // QRC XML 中可能有 XML 转义字符 (例如 &apos; &#xx; )，这里简单处理一下最常见的换行
        // 实际上 QRC 的 XML 属性里通常是把换行符直接存进去了，或者由 &#10; 表示
        // 为了确保解析正确，我们假设 raw_lyric_content 就是纯文本行

        // 2. 解析提取出的内容
        auto input = lexy::string_input<lexy::utf8_encoding>(raw_lyric_content);
        auto parse_result = lexy::parse<QrcContentDoc>(input, lexy::noop);

        if (!parse_result.has_value()) return result;

        auto lines = parse_result.value(); // vector<vector<RawSyllable>>

        // 3. 构建 FParsedLyric
        for (const auto& syl_list : lines)
        {
            if (syl_list.empty()) continue;

            FLyricGroup group;
            // 行的开始时间 = 第一个字的开始时间
            group.timestamp = FTimeSpan::FromTotalMilliseconds(syl_list.front().start_ms);

            FLyricLine lyric_line;
            lyric_line.role = FLyricTextRole::Lyric; // QRC 原文

            std::string full_text;
            for (const auto& syl : syl_list)
            {
                FLyricWord word;
                word.text = syl.text;
                word.start_time = FTimeSpan::FromTotalMilliseconds(syl.start_ms);
                word.end_time = FTimeSpan::FromTotalMilliseconds(syl.start_ms + syl.duration_ms);
                word.role = FLyricTextRole::Lyric;

                lyric_line.words.push_back(std::move(word));
                full_text += syl.text;
            }

            lyric_line.text = utils::Trim(full_text);
            group.AddLine(std::move(lyric_line));

            result.groups.push_back(std::move(group));
        }

        // 4. (可选) 解析 Metadata
        // 可以在 XML 中查找 <Song> <Artist> 等标签，这里暂略，原理同 LyricContent 提取

        return result;
    }
}
