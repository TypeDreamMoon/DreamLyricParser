#include "DreamLyricParser/Parsers/Parser_YRC.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <vector>
#include <string>
#include <sstream>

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
        // 辅助工具: JSON 字符串提取与反转义
        // =========================================================

        // 简单的 JSON 字符串反转义 (处理 \" \\ \n 等)
        std::string UnescapeJsonString(const std::string& input)
        {
            std::string res;
            res.reserve(input.size());
            for (size_t i = 0; i < input.size(); ++i)
            {
                if (input[i] == '\\' && i + 1 < input.size())
                {
                    char next = input[i + 1];
                    switch (next)
                    {
                    case '\"': res += '\"';
                        break;
                    case '\\': res += '\\';
                        break;
                    case '/': res += '/';
                        break;
                    case 'b': res += '\b';
                        break;
                    case 'f': res += '\f';
                        break;
                    case 'n': res += '\n';
                        break;
                    case 'r': res += '\r';
                        break;
                    case 't': res += '\t';
                        break;
                    default: res += next;
                        break; // 未知转义，保留原样
                    }
                    i++;
                }
                else
                {
                    res += input[i];
                }
            }
            return res;
        }

        // 提取 JSON 中的 "lyric" 字段
        std::string ExtractLyricField(const std::string& json, const std::string& fieldName = "lyric")
        {
            // 简单的查找逻辑: "key" \s* : \s* "value"
            std::string key = "\"" + fieldName + "\"";
            size_t keyPos = json.find(key);
            if (keyPos == std::string::npos) return "";

            // 找冒号
            size_t colonPos = json.find(':', keyPos + key.size());
            if (colonPos == std::string::npos) return "";

            // 找值的起始引号
            size_t valStart = json.find('\"', colonPos + 1);
            if (valStart == std::string::npos) return "";
            valStart++; // 跳过引号

            // 找值的结束引号 (注意转义的引号 \")
            size_t valEnd = valStart;
            while (true)
            {
                valEnd = json.find('\"', valEnd);
                if (valEnd == std::string::npos) break; // 格式错误?
                if (json[valEnd - 1] != '\\') break; // 找到非转义的引号
                valEnd++; // 跳过转义引号继续找
            }

            if (valEnd == std::string::npos) return "";

            return UnescapeJsonString(json.substr(valStart, valEnd - valStart));
        }

        // =========================================================
        // Lexy Grammar: YRC 核心内容解析
        // 格式: [start,duration](text,duration,cursor)(text,duration,cursor)...
        // =========================================================

        struct RawYrcWord
        {
            std::string text;
            int duration;
            int cursor; // 相对行开始的偏移
        };

        struct RawYrcLine
        {
            int start_ms;
            int duration_ms;
            std::vector<RawYrcWord> words;
        };

        struct RawYrcResult
        {
            std::vector<RawYrcLine> lines;
        };

        constexpr auto recovery_token = dsl::lit_c<'\n'>;

        // --- Word: (text,duration,cursor) ---
        struct YrcWordRule
        {
            static constexpr auto rule = []
            {
                // 内容: 直到遇到逗号 (YRC 格式里字和时间用逗号分隔)
                // 注意：如果歌词内容包含逗号，这里可能会误判。
                // 但 YRC 规范格式比较严格，(text,int,int)，且 text 很少包含逗号。
                // 为了更严谨，可以使用 "非逗号的字符"
                auto text_content = dsl::capture(dsl::token(dsl::while_(dsl::code_point - dsl::lit_c<','>)));

                auto duration = dsl::integer<int>(dsl::digits<>);
                auto cursor = dsl::integer<int>(dsl::digits<>);

                // 组合: ( text , duration , cursor )
                // dsl::parenthesized 自动匹配 ()
                return dsl::parenthesized(
                    text_content + dsl::comma +
                    duration + dsl::comma +
                    cursor
                );
            }();

            static constexpr auto value = lexy::callback<RawYrcWord>(
                [](auto text, int dur, int cur)
                {
                    return RawYrcWord{std::string(text.begin(), text.end()), dur, cur};
                });
        };

        // --- Line Header: [start, duration] ---
        struct YrcLineHeaderRule
        {
            static constexpr auto rule = []
            {
                auto start = dsl::integer<int>(dsl::digits<>);
                auto duration = dsl::integer<int>(dsl::digits<>);
                return dsl::square_bracketed(start + dsl::comma + duration);
            }();

            static constexpr auto value = lexy::construct<std::pair<int, int>>;
        };

        // --- Word List ---
        // 必须处理 "List of Words" 的分支条件
        struct YrcWordListRule
        {
            // 只要看到 '(', 就说明还有一个 Word
            static constexpr auto rule = dsl::list(
                dsl::peek(dsl::lit_c<'('>) >> dsl::p<YrcWordRule>
            );

            static constexpr auto value = lexy::as_list<std::vector<RawYrcWord>>;
        };

        // --- Line ---
        struct YrcLineRule
        {
            static constexpr auto rule = []
            {
                auto header = dsl::p<YrcLineHeaderRule>;
                auto words = dsl::p<YrcWordListRule>;
                return header + words;
            }();

            static constexpr auto value = lexy::callback<RawYrcLine>(
                [](std::pair<int, int> header, std::vector<RawYrcWord>&& words)
                {
                    return RawYrcLine{header.first, header.second, std::move(words)};
                });
        };

        // --- Document ---
        struct YrcDoc
        {
            static constexpr auto rule = []
            {
                // 行总是以 '[' 开头
                auto is_line = dsl::peek(dsl::lit_c<'['>);

                auto line = is_line >> dsl::p<YrcLineRule>;

                return dsl::terminator(dsl::eof).list(
                    dsl::try_(line, dsl::until(recovery_token))
                );
            }();

            static constexpr auto value = lexy::as_list<std::vector<RawYrcLine>>;
        };
    } // namespace

    // =========================================================
    // 实现
    // =========================================================

    Parser_YRC::Parser_YRC() = default;
    Parser_YRC::~Parser_YRC() = default;

    bool Parser_YRC::CanParse(const FLyricString& content) const
    {
        // YRC 特征: 包含 "lyric" 键且包含 [start,dur](... 结构
        // 或者直接就是一个 YRC 字符串
        bool is_json = content.find("\"lyric\"") != std::string::npos;
        bool has_yrc_pattern = content.find("](") != std::string::npos;
        return is_json || has_yrc_pattern;
    }

    FParsedLyric Parser_YRC::Parse(const FLyricString& content, const FParserOptions& options) const
    {
        FParsedLyric result;

        // 1. 提取内容
        std::string raw_content;

        // 判断是 JSON 还是纯文本 (以防用户直接传了解包后的 YRC)
        if (content.find("{") != std::string::npos && content.find("\"lyric\"") != std::string::npos)
        {
            raw_content = ExtractLyricField(content, "lyric");
            // 还可以尝试提取 "tlyric" 作为翻译，但这需要修改 Parser 接口支持双输入或二次 Parse
            // 目前只解析主歌词
        }
        else
        {
            raw_content = content;
        }

        if (raw_content.empty()) return result;

        // 2. Lexy 解析
        auto input = lexy::string_input<lexy::utf8_encoding>(raw_content);
        auto parse_result = lexy::parse<YrcDoc>(input, lexy::noop);

        if (!parse_result.has_value()) return result;

        auto lines = parse_result.value(); // vector<RawYrcLine>

        // 3. 构建结果
        // 假设 YRC 数据已经是排序好的
        for (const auto& yrc_line : lines)
        {
            FLyricGroup group;
            group.timestamp = FTimeSpan::FromTotalMilliseconds(yrc_line.start_ms);

            FLyricLine lyric_line;
            lyric_line.role = FLyricTextRole::Lyric;

            std::string full_text;

            for (const auto& w : yrc_line.words)
            {
                FLyricWord word;
                word.text = w.text;
                word.role = FLyricTextRole::Lyric;

                // YRC 计算公式：
                // Start = LineStart + Cursor
                // End   = Start + Duration
                int64_t w_start = yrc_line.start_ms + w.cursor;
                int64_t w_end = w_start + w.duration;

                word.start_time = FTimeSpan::FromTotalMilliseconds(w_start);
                word.end_time = FTimeSpan::FromTotalMilliseconds(w_end);

                lyric_line.words.push_back(std::move(word));
                full_text += w.text;
            }

            lyric_line.text = utils::Trim(full_text);
            group.AddLine(std::move(lyric_line));

            result.groups.push_back(std::move(group));
        }

        return result;
    }
}
