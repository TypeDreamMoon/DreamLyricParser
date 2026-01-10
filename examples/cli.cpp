#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
#include <memory>
#include <iomanip>

// 引入核心类型
#include "DreamLyricParser/Types.hpp"

// 引入你实现的解析器头文件
// 注意：确保这些文件在你之前的步骤中已经创建
#include "DreamLyricParser/Parsers/Parser_LRC.hpp"
#include "DreamLyricParser/Parsers/Parser_ESLyric.hpp"
#include "DreamLyricParser/Parsers/Parser_YRC.hpp"
#include "DreamLyricParser/Parsers/Parser_QRC.hpp"
#include "DreamLyricParser/Parsers/Parser_LYS.hpp"

using namespace dream_lyric_parser;
using namespace dream_lyric_parser::parser;

// =========================================================
// 辅助函数：读取文件内容
// =========================================================
std::string ReadFile(const std::string& path)
{
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "无法打开文件: " << path << std::endl;
        return "";
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// =========================================================
// 辅助函数：打印时间
// =========================================================
std::string FormatTime(const FTimeSpan& ts)
{
    // 使用 FTimeSpan 自身的 ToString 或者手动格式化
    // 这里为了直观，手动输出 total ms
    return "[" + ts.ToString(false, 3) + " / " + std::to_string(ts.ToTotalMilliseconds()) + "ms]";
}

// =========================================================
// 辅助函数：打印解析结果
// =========================================================
void PrintParsedLyric(const FParsedLyric& lyric)
{
    std::cout << "\n========== 解析结果 ==========\n";

    // 1. 打印元数据
    std::cout << "[Metadata]\n";
    if (lyric.metadata.items.empty())
    {
        std::cout << "  (无)\n";
    }
    else
    {
        for (const auto& [key, val] : lyric.metadata.items)
        {
            std::cout << "  " << key << ": " << val << "\n";
        }
    }

    // 2. 打印歌词组
    std::cout << "\n[Lyric Groups] Count: " << lyric.groups.size() << "\n";

    int group_idx = 0;
    for (const auto& group : lyric.groups)
    {
        std::cout << "  #" << group_idx++ << " Time: " << FormatTime(group.timestamp) << "\n";

        for (const auto& line : group.GetLines())
        {
            std::string role_str = "Unknown";
            if (line.role == FLyricTextRole::Lyric) role_str = "Lyric";
            else if (line.role == FLyricTextRole::Translation) role_str = "Trans";
            else if (line.role == FLyricTextRole::Romanization) role_str = "Romaji";

            std::cout << "    [" << role_str << "] \"" << line.text << "\"\n";

            // 如果包含逐字数据 (Words)，打印细节
            if (!line.words.empty())
            {
                std::cout << "      Words (" << line.words.size() << "): ";
                for (const auto& w : line.words)
                {
                    std::cout << "|" << w.text << "(";
                    std::cout << w.start_time.ToTotalMilliseconds();
                    if (w.end_time.has_value())
                    {
                        std::cout << "-" << w.end_time->ToTotalMilliseconds();
                    }
                    std::cout << "ms)| ";
                }
                std::cout << "\n";
            }
        }
        std::cout << "--------------------------------------------------\n";
    }
    std::cout << "==============================\n\n";
}

// =========================================================
// 主程序
// =========================================================
int main(int argc, char* argv[])
{
    // 设置控制台输出编码 (Windows下防止中文乱码)
#ifdef _WIN32
    system("chcp 65001");
#endif

    std::cout << "DreamLyricParser CLI Test Tool\n";
    std::cout << "Supported Formats: LRC, ESLyric, YRC, QRC, LYS\n\n";

    while (true)
    {
        std::cout << "请输入歌词文件路径 (输入 'q' 退出): ";
        std::string path;
        std::getline(std::cin, path);

        if (path == "q" || path == "Q") break;
        if (path.empty()) continue;

        // 去除可能的引号 (如从资源管理器复制路径时带的)
        if (path.front() == '"' && path.back() == '"')
        {
            path = path.substr(1, path.size() - 2);
        }

        std::string content = ReadFile(path);
        if (content.empty()) continue;

        std::cout << "\n请选择解析格式:\n";
        std::cout << "1. LRC (Standard)\n";
        std::cout << "2. ESLyric (Word-based)\n";
        std::cout << "3. YRC (Netease)\n";
        std::cout << "4. QRC (QQ Music)\n";
        std::cout << "5. LYS (Lyricify)\n";
        std::cout << "0. 自动检测 (基于 CanParse)\n";
        std::cout << "选择: ";

        int choice;
        if (!(std::cin >> choice))
        {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            continue;
        }
        std::cin.ignore(); // 消耗换行符

        std::unique_ptr<IParserLyric> parser;

        switch (choice)
        {
        case 1: parser = std::make_unique<Parser_LRC>();
            break;
        case 2: parser = std::make_unique<Parser_ESLyric>();
            break;
        case 3: parser = std::make_unique<Parser_YRC>();
            break;
        case 4: parser = std::make_unique<Parser_QRC>();
            break;
        case 5: parser = std::make_unique<Parser_LYS>();
            break;
        case 0:
            // 简单的自动检测逻辑
            {
                std::vector<std::unique_ptr<IParserLyric>> candidates;
                candidates.push_back(std::make_unique<Parser_YRC>());
                candidates.push_back(std::make_unique<Parser_QRC>());
                candidates.push_back(std::make_unique<Parser_LYS>());
                candidates.push_back(std::make_unique<Parser_ESLyric>());
                candidates.push_back(std::make_unique<Parser_LRC>()); // LRC 放在最后，因为它最宽松

                bool found = false;
                for (auto& cand : candidates)
                {
                    if (cand->CanParse(content))
                    {
                        std::cout << "检测到格式匹配，正在解析...\n";
                        parser = std::move(cand);
                        found = true;
                        break;
                    }
                }
                if (!found) std::cout << "未检测到已知格式，尝试使用 LRC 解析...\n";
                if (!parser) parser = std::make_unique<Parser_LRC>();
            }
            break;
        default:
            std::cout << "无效选项，默认使用 LRC\n";
            parser = std::make_unique<Parser_LRC>();
            break;
        }

        // 配置选项
        FParserOptions options;
        // 可以在这里设置 options.grouping，例如:
        // options.grouping.sequence = { FLyricTextRole::Lyric, FLyricTextRole::Translation };

        try
        {
            FParsedLyric result = parser->Parse(content, options);
            PrintParsedLyric(result);
        }
        catch (const std::exception& e)
        {
            std::cerr << "解析过程中发生异常: " << e.what() << "\n";
        }
    }

    return 0;
}
