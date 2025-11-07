// DreamLyricParser CLI example
// SPDX-License-Identifier: MIT

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "DreamLyricParser/DreamLyricParser.hpp"

using namespace dream_lyric_parser;

namespace {

std::string RoleToString(FLyricTextRole role) {
    switch (role) {
        case FLyricTextRole::Lyric:
            return "Lyric";
        case FLyricTextRole::Romanization:
            return "Romanization";
        case FLyricTextRole::Translation:
            return "Translation";
        default:
            return "None";
    }
}

std::optional<FLyricTextRole> ParseRole(const std::string& value) {
    if (value == "Lyric" || value == "lyric") {
        return FLyricTextRole::Lyric;
    }
    if (value == "Romanization" || value == "romanization" || value == "romaji") {
        return FLyricTextRole::Romanization;
    }
    if (value == "Translation" || value == "translation" || value == "trans") {
        return FLyricTextRole::Translation;
    }
    if (value == "None" || value == "none") {
        return FLyricTextRole::None;
    }
    return std::nullopt;
}

std::vector<std::string> Split(const std::string& input, char delimiter) {
    std::vector<std::string> tokens;
    std::string current;
    for (char ch : input) {
        if (ch == delimiter) {
            tokens.emplace_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    tokens.emplace_back(current);
    return tokens;
}

std::string Trim(std::string value) {
    const auto start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const auto end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

void PrintUsage(const char* executable) {
    std::cout << "Usage: " << executable << " <file> [--format=line|word|es|srt|ass]"
              << " [--sequence=Lyric,Translation,Romanization] [--fallback=Lyric]" << std::endl;
}

FParserFormat ParseFormat(const std::string& value) {
    if (value == "line" || value == "linebyline") {
        return FParserFormat::LrcLineByLine;
    }
    if (value == "word" || value == "wordbyword") {
        return FParserFormat::LrcWordByWord;
    }
    if (value == "es" || value == "eslyric") {
        return FParserFormat::LrcEsLyric;
    }
    if (value == "srt") {
        return FParserFormat::Srt;
    }
    if (value == "ass") {
        return FParserFormat::Ass;
    }
    return FParserFormat::LrcEsLyric;
}

void ConfigureGrouping(FParserOptions& options, const std::string& sequence_value, const std::string& fallback_value) {
    if (!sequence_value.empty()) {
        options.grouping.sequence.clear();
        for (std::string token : Split(sequence_value, ',')) {
            token = Trim(token);
            if (token.empty()) {
                continue;
            }
            if (auto role = ParseRole(token)) {
                options.grouping.sequence.push_back(*role);
            }
        }
    }

    if (!fallback_value.empty()) {
        if (auto role = ParseRole(fallback_value)) {
            options.grouping.fallback = *role;
        }
    }

    if (options.grouping.sequence.empty()) {
        options.grouping = FGroupingRule::Default();
    }
}

void PrintParsedLyric(const FParsedLyric& parsed) {
    std::cout << "Metadata:" << std::endl;
    for (const auto& [key, value] : parsed.metadata.items) {
        std::cout << "  " << key << ": " << value << std::endl;
    }

    std::cout << "\nGroups:" << std::endl;
    for (const auto& group : parsed.groups) {
        std::cout << "- Time: " << group.timestamp.ToString(true) << " Flags: ";
        std::cout << (HasFlag(group.flags, FLyricTextRole::Lyric) ? "L" : "-");
        std::cout << (HasFlag(group.flags, FLyricTextRole::Romanization) ? "R" : "-");
        std::cout << (HasFlag(group.flags, FLyricTextRole::Translation) ? "T" : "-") << '\n';

        for (const auto& line : group.lines) {
            std::cout << "    * [" << RoleToString(line.role) << "] " << line.text << '\n';
            for (const auto& word : line.words) {
                std::cout << "        - " << word.text << " @ " << word.start_time.ToString();
                if (word.end_time) {
                    std::cout << " -> " << word.end_time->ToString();
                }
                std::cout << '\n';
            }
        }
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        PrintUsage(argv[0]);
        return 1;
    }

    std::string file_path = argv[1];
    FParserFormat format = FParserFormat::LrcEsLyric;
    std::string sequence_argument;
    std::string fallback_argument;

    for (int i = 2; i < argc; ++i) {
        std::string argument = argv[i];
        if (argument.rfind("--format=", 0) == 0) {
            format = ParseFormat(argument.substr(9));
        } else if (argument.rfind("--sequence=", 0) == 0) {
            sequence_argument = argument.substr(11);
        } else if (argument.rfind("--fallback=", 0) == 0) {
            fallback_argument = argument.substr(11);
        } else if (argument == "--help" || argument == "-h") {
            PrintUsage(argv[0]);
            return 0;
        } else {
            std::cerr << "Unknown argument: " << argument << std::endl;
            PrintUsage(argv[0]);
            return 1;
        }
    }

    std::ifstream input(file_path);
    if (!input) {
        std::cerr << "Failed to open file: " << file_path << std::endl;
        return 1;
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string content = buffer.str();

    auto parser = CreateParser(format);
    if (!parser) {
        std::cerr << "Failed to create parser." << std::endl;
        return 1;
    }

    if (!parser->CanParse(content)) {
        std::cerr << "Warning: parser does not recognize this format; attempting parse anyway." << std::endl;
    }

    FParserOptions options;
    ConfigureGrouping(options, sequence_argument, fallback_argument);

    try {
        const FParsedLyric parsed = parser->Parse(content, options);
        PrintParsedLyric(parsed);
    } catch (const std::exception& ex) {
        std::cerr << "Failed to parse lyrics: " << ex.what() << std::endl;
        return 1;
    }

    return 0;
}


