// DreamLyricParser - ASS parser implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_Ass.hpp"
#include "DreamLyricParser/DreamLyricParserConstant.hpp"
#include "DreamLyricParser/Parser_TimeGroup.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <algorithm>
#include <regex>
#include <sstream>

namespace dream_lyric_parser {

using namespace constants;
using namespace utils;

namespace {

FTimeSpan ParseAssTimestamp(const std::string& timestamp_str) {
    if (timestamp_str.empty()) {
        return FTimeSpan();
    }
    static const std::regex pattern(ASS_TIMESTAMP_PATTERN);
    std::smatch match;
    if (std::regex_match(timestamp_str, match, pattern)) {
        try {
            int hours = std::stoi(match.str(1));
            int minutes = std::stoi(match.str(2));
            int seconds = std::stoi(match.str(3));
            int centiseconds = std::stoi(match.str(4));
            int milliseconds = centiseconds * 10;
            return FTimeSpan(hours, minutes, seconds, milliseconds);
        } catch (...) {
            return FTimeSpan();
        }
    }
    return FTimeSpan();
}

void ProcessKaraokeTags(const std::string& text, FTimeSpan start_time, std::vector<FLyricWord>& words, std::string& clean_text) {
    if (text.empty()) {
        clean_text.clear();
        return;
    }
    
    static const std::regex karaoke_pattern(ASS_KARAOKE_PATTERN);
    std::sregex_iterator begin(text.begin(), text.end(), karaoke_pattern);
    std::sregex_iterator end;
    
    int64_t current_time_ms = start_time.ToTotalMilliseconds();
    clean_text.clear();
    words.clear();
    
    clean_text.reserve(text.size());
    
    // 记录已处理的位置，用于处理标签之间的普通文本
    size_t last_pos = 0;
    
    for (auto it = begin; it != end; ++it) {
        const auto& match = *it;
        
        // 处理标签之前的普通文本
        size_t match_pos = match.position(0);
        if (match_pos > last_pos) {
            std::string plain_text = text.substr(last_pos, match_pos - last_pos);
            plain_text = Trim(plain_text);
            if (!plain_text.empty()) {
                clean_text.append(plain_text);
            }
        }
        
        try {
            int duration_centiseconds = std::stoi(match.str(1));
            int duration_ms = duration_centiseconds * 10;
            std::string character = Trim(match.str(2));
            
            if (character.empty()) {
                last_pos = match.position(0) + match.length(0);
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
            
            clean_text.append(word.text);
            words.emplace_back(std::move(word));
            
            last_pos = match.position(0) + match.length(0);
        } catch (...) {
            last_pos = match.position(0) + match.length(0);
            continue;
        }
    }
    
    // 处理最后剩余的普通文本
    if (last_pos < text.length()) {
        std::string plain_text = text.substr(last_pos);
        plain_text = Trim(plain_text);
        if (!plain_text.empty()) {
            clean_text.append(plain_text);
        }
    }
}

std::vector<std::string> SplitDialogueLine(const std::string& line) {
    std::vector<std::string> parts;
    if (line.empty()) {
        return parts;
    }
    
    parts.reserve(10);
    std::string current;
    current.reserve(64);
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

    if (content.empty()) {
        return result;
    }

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
        
        if (!StartsWith(trimmed, "Dialogue:")) {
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
        
        if (parts.size() > 10) {
            size_t additional_size = 0;
            for (size_t i = 10; i < parts.size(); ++i) {
                additional_size += parts[i].size() + 1;
            }
            text.reserve(text.size() + additional_size);
            for (size_t i = 10; i < parts.size(); ++i) {
                text += "," + parts[i];
            }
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

