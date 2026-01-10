#include <iostream>
#include <string>
#include <vector>
#include <memory>
#include <iomanip>

// 引入核心类型
#include "DreamLyricParser/Types.hpp"

// 引入解析器
#include "DreamLyricParser/Parsers/Parser_LRC.hpp"
#include "DreamLyricParser/Parsers/Parser_ESLyric.hpp"
#include "DreamLyricParser/Parsers/Parser_YRC.hpp"
#include "DreamLyricParser/Parsers/Parser_QRC.hpp"
#include "DreamLyricParser/Parsers/Parser_LYS.hpp"

using namespace dream_lyric_parser;
using namespace dream_lyric_parser::parser;

// =========================================================
// 工具函数：打印解析结果
// =========================================================
void PrintResult(const std::string& testName, const FParsedLyric& result)
{
    std::cout << "\n------------------------------------------------------------\n";
    std::cout << "TEST: " << testName << "\n";
    std::cout << "------------------------------------------------------------\n";

    // 1. 元数据
    if (!result.metadata.items.empty())
    {
        std::cout << "[Metadata]\n";
        for (const auto& [k, v] : result.metadata.items)
        {
            std::cout << "  " << k << ": " << v << "\n";
        }
    }

    // 2. 歌词行
    std::cout << "[Content] (" << result.groups.size() << " groups)\n";
    for (const auto& group : result.groups)
    {
        // 打印时间戳 (Total ms)
        std::cout << "  @" << std::setw(5) << group.timestamp.ToTotalMilliseconds() << "ms | ";

        // 打印组内的行 (原文/翻译)
        for (const auto& line : group.GetLines())
        {
            std::string roleTag = "[L]";
            if (line.role == FLyricTextRole::Translation) roleTag = "[T]";
            else if (line.role == FLyricTextRole::Romanization) roleTag = "[R]";

            std::cout << roleTag << " " << line.text << "\n";

            // 如果有逐字数据，打印详情
            if (!line.words.empty())
            {
                std::cout << "            > Words: ";
                for (const auto& w : line.words)
                {
                    std::cout << "[" << w.text
                        << " " << w.start_time.ToTotalMilliseconds();
                    if (w.end_time.has_value())
                    {
                        std::cout << "-" << w.end_time->ToTotalMilliseconds();
                    }
                    std::cout << "] ";
                }
                std::cout << "\n";
            }
        }
    }
    std::cout << "------------------------------------------------------------\n";
}

// =========================================================
// 测试用例生成器
// =========================================================

void Test_LRC()
{
    std::cout << "正在生成 LRC 测试数据...\n";
    // 测试点：标准格式、元数据、相同时间戳合并(翻译)、不同毫秒精度
    std::string content =
        "[ti:Dream Parser Test]\n"
        "[ar:Developer]\n"
        "[00:01.00]Hello World\n"
        "[00:02.50]Simple Line\n"
        "[00:05.00]Original Lyrics\n"
        "[00:05.00]翻译歌词 (Translation)\n" // 应该被合并到上一行
        "[00:10.123]High Precision Time\n";

    Parser_LRC parser;
    // 配置：遇到相同时间戳的第二行视为翻译
    FParserOptions opts;
    opts.grouping.sequence = {FLyricTextRole::Lyric, FLyricTextRole::Translation};

    auto result = parser.Parse(content, opts);
    PrintResult("LRC (Standard)", result);
}

void Test_ESLyric()
{
    std::cout << "正在生成 ESLyric 测试数据...\n";
    // 测试点：字间时间戳 <mm:ss.xx>
    std::string content =
        "[00:01.00]逐<00:01.20>字<00:01.50>歌<00:01.80>词\n"
        "[00:02.00]Word<00:02.50>By<00:03.00>Word\n";

    Parser_ESLyric parser;
    auto result = parser.Parse(content, FParserOptions());
    PrintResult("ESLyric (Word Sync)", result);
}

void Test_YRC()
{
    std::cout << "正在生成 YRC (Netease) 测试数据...\n";
    // 测试点：JSON 包装、相对游标 (cursor)、转义字符
    // 格式: [start,dur](text,dur,cursor)...
    // 第一行: Start=1000, Dur=1000. Words: "A"(0ms offset), "B"(500ms offset)
    // 注意 JSON 中的双引号转义
    std::string content =
        "{"
        "\"lyric\": \"[1000,1000](A,500,0)(B,500,500)\\n"
        "[2000,2000](Tes,1000,0)(ting,1000,1000)\""
        "}";

    Parser_YRC parser;
    auto result = parser.Parse(content, FParserOptions());
    PrintResult("YRC (JSON + Cursor)", result);
}

void Test_QRC()
{
    std::cout << "正在生成 QRC (QQ Music) 测试数据...\n";
    // 测试点：XML 属性提取、混合 LYS 格式
    // 格式: [start,dur]text
    std::string content =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<QrcHead>\n"
        "  <Lyric_1 LyricContent=\"[1000,500]Q[1500,500]Q\\n[2000,1000]Music\" />\n"
        "</QrcHead>";

    Parser_QRC parser;
    auto result = parser.Parse(content, FParserOptions());
    PrintResult("QRC (XML + Duration)", result);
}

void Test_LYS()
{
    std::cout << "正在生成 LYS (Lyricify) 测试数据...\n";
    // 测试点：[start,dur]text 纯文本流
    std::string content =
        "[lyricify syllable]\n"
        "[1000,200]He[1200,300]llo [1500,500]World\n"
        "[3000,1000]Next Line";

    Parser_LYS parser;
    auto result = parser.Parse(content, FParserOptions());
    PrintResult("LYS (Syllable Sync)", result);
}

// =========================================================
// 主函数
// =========================================================
int main()
{
    // 防止 Windows 中文乱码
#ifdef _WIN32
    system("chcp 65001 > nul");
#endif

    std::cout << "========================================\n";
    std::cout << "   DreamLyricParser Self-Test Suite     \n";
    std::cout << "========================================\n\n";

    try
    {
        Test_LRC();
        Test_ESLyric();
        Test_YRC();
        Test_QRC();
        Test_LYS();
    }
    catch (const std::exception& e)
    {
        std::cerr << "CRITICAL ERROR: " << e.what() << "\n";
        return 1;
    }

    std::cout << "\n所有测试执行完毕。\n";
    std::cout << "按回车键退出...";
    std::cin.get();

    return 0;
}
