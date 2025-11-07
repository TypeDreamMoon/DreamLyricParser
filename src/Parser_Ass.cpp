// DreamLyricParser - ASS parser implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_Ass.hpp"
#include "DreamLyricParser/DreamLyricParserConstant.hpp"
#include "DreamLyricParser/Parser_TimeGroup.hpp"

#include <algorithm>
#include <regex>
#include <sstream>

namespace dream_lyric_parser {

using namespace constants;

namespace {

std::string Trim(const std::string& value) {
    const auto start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const auto end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

FTimeSpan ParseAssTimestamp(const std::string& timestamp_str) {
    static const std::regex pattern(ASS_TIMESTAMP_PATTERN);
    std::smatch match;
    if (std::regex_match(timestamp_str, match, pattern)) {
        int hours = std::stoi(match.str(1));
        int minutes = std::stoi(match.str(2));
        int seconds = std::stoi(match.str(3));
        int centiseconds = std::stoi(match.str(4));
        int milliseconds = centiseconds * 10;
        return FTimeSpan(hours, minutes, seconds, milliseconds);
    }
    return FTimeSpan();
}

void ProcessKaraokeTags(const std::string& text, FTimeSpan start_time, std::vector<FLyricWord>& words, std::string& clean_text) {
    static const std::regex karaoke_pattern(ASS_KARAOKE_PATTERN);
    std::sregex_iterator begin(text.begin(), text.end(), karaoke_pattern);
    std::sregex_iterator end;
    
    int64_t current_time_ms = start_time.ToTotalMilliseconds();
    clean_text.clear();
    
    for (auto it = begin; it != end; ++it) {
        const auto& match = *it;
        int duration_centiseconds = std::stoi(match.str(1));
        int duration_ms = duration_centiseconds * 10;
        std::string character = Trim(match.str(2));
        
        if (character.empty()) {
            continue;
        }
        
        FTimeSpan word_start = FTimeSpan::FromTotalMilliseconds(current_time_ms);
        current_time_ms += duration_ms;
        FTimeSpan word_end = FTimeSpan::FromTotalMilliseconds(current_time_ms);
        
        FLyricWord word;
        word.text = character;
        word.start_time = word_start;
        word.end_time = word_end;
        word.role = FLyricTextRole::Lyric;
        words.emplace_back(std::move(word));
        
        clean_text.append(character);
    }
}

std::vector<std::string> SplitDialogueLine(const std::string& line) {
    std::vector<std::string> parts;
    std::string current;
    bool in_quotes = false;
    
    for (size_t i = 0; i < line.length(); ++i) {
        char ch = line[i];
        
        if (ch == ',' && !in_quotes) {
            parts.emplace_back(Trim(current));
            current.clear();
        } else if (ch == '"') {
            in_quotes = !in_quotes;
        } else {
            current.push_back(ch);
        }
    }
    
    if (!current.empty()) {
        parts.emplace_back(Trim(current));
    }
    
    return parts;
}

}  // namespace

bool FParserAss::CanParse(const std::string& content) const {
    return content.find("[Events]") != std::string::npos || 
           content.find("Dialogue:") != std::string::npos;
}

FParsedLyric FParserAss::Parse(const std::string& content, const FParserOptions& options) const {
    return ParseInternal(content, options);
}

FParsedLyric FParserAss::ParseInternal(const std::string& content, const FParserOptions& options) {
    FParsedLyric result;
    FParserTimeGroup grouper(options.grouping);

    std::istringstream stream(content);
    std::string line;
    bool in_events_section = false;

    while (std::getline(stream, line)) {
        std::string trimmed = Trim(line);
        
        if (trimmed.find("[Events]") != std::string::npos) {
            in_events_section = true;
            continue;
        }
        
        if (!in_events_section) {
            continue;
        }
        
        if (trimmed.find("Dialogue:") != 0) {
            continue;
        }
        
        std::vector<std::string> parts = SplitDialogueLine(trimmed);
        if (parts.size() < 10) {
            continue;
        }
        
        std::string start_time_str = parts[1];
        std::string end_time_str = parts[2];
        std::string style = parts[3];
        std::string text = parts[9];
        
        for (size_t i = 10; i < parts.size(); ++i) {
            text += "," + parts[i];
        }
        
        FTimeSpan start_time = ParseAssTimestamp(start_time_str);
        FTimeSpan end_time = ParseAssTimestamp(end_time_str);
        
        if (start_time.ToTotalMilliseconds() == 0) {
            continue;
        }
        
        FLyricTextRole role = FLyricTextRole::None;
        if (style == ASS_STYLE_ORIG) {
            role = FLyricTextRole::Lyric;
        } else if (style == ASS_STYLE_TS) {
            role = FLyricTextRole::Translation;
        } else if (style == ASS_STYLE_ROMA) {
            role = FLyricTextRole::Romanization;
        }
        
        FLyricLine lyric_line;
        lyric_line.role = role;
        
        std::vector<FLyricWord> words;
        std::string clean_text;
        ProcessKaraokeTags(text, start_time, words, clean_text);
        
        if (!words.empty()) {
            lyric_line.words = std::move(words);
            lyric_line.text = clean_text;
        } else {
            lyric_line.text = text;
        }
        
        if (!lyric_line.text.empty() || !lyric_line.words.empty()) {
            grouper.AddLine(start_time, std::move(lyric_line));
        }
    }

    result.groups = grouper.Consume();
    return result;
}

}  // namespace dream_lyric_parser

