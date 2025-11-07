// DreamLyricParser - SRT parser implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_Srt.hpp"
#include "DreamLyricParser/DreamLyricParserConstant.hpp"
#include "DreamLyricParser/Parser_TimeGroup.hpp"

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

FTimeSpan ParseSrtTimestamp(const std::string& timestamp_str) {
    static const std::regex pattern(SRT_TIMESTAMP_PATTERN);
    std::smatch match;
    if (std::regex_match(timestamp_str, match, pattern)) {
        int hours = std::stoi(match.str(1));
        int minutes = std::stoi(match.str(2));
        int seconds = std::stoi(match.str(3));
        int milliseconds = std::stoi(match.str(4));
        return FTimeSpan(hours, minutes, seconds, milliseconds);
    }
    return FTimeSpan();
}

}  // namespace

bool FParserSrt::CanParse(const std::string& content) const {
    static const std::regex timestamp_pattern(SRT_TIMESTAMP_LINE_PATTERN);
    return std::regex_search(content, timestamp_pattern);
}

FParsedLyric FParserSrt::Parse(const std::string& content, const FParserOptions& options) const {
    return ParseInternal(content, options);
}

FParsedLyric FParserSrt::ParseInternal(const std::string& content, const FParserOptions& options) {
    FParsedLyric result;
    FParserTimeGroup grouper(options.grouping);

    std::istringstream stream(content);
    std::string line;
    
    enum class ParseState {
        Sequence,
        Timestamp,
        Content
    };
    
    ParseState state = ParseState::Sequence;
    FTimeSpan start_time;
    FTimeSpan end_time;
    std::vector<std::string> content_lines;

    while (std::getline(stream, line)) {
        std::string trimmed = Trim(line);
        
        if (trimmed.empty()) {
            if (state == ParseState::Content && !content_lines.empty()) {
                FTimeSpan line_timestamp = start_time;
                for (const auto& content_line : content_lines) {
                    FLyricLine lyric_line;
                    lyric_line.role = FLyricTextRole::None;
                    lyric_line.text = Trim(content_line);
                    if (!lyric_line.text.empty()) {
                        grouper.AddLine(line_timestamp, std::move(lyric_line));
                    }
                }
                content_lines.clear();
            }
            state = ParseState::Sequence;
            continue;
        }

        switch (state) {
            case ParseState::Sequence: {
                static const std::regex seq_pattern(SRT_SEQUENCE_PATTERN);
                if (std::regex_match(trimmed, seq_pattern)) {
                    state = ParseState::Timestamp;
                }
                break;
            }
            case ParseState::Timestamp: {
                static const std::regex timestamp_pattern(SRT_TIMESTAMP_LINE_PATTERN);
                std::smatch match;
                if (std::regex_search(trimmed, match, timestamp_pattern)) {
                    start_time = ParseSrtTimestamp(match.str(1));
                    end_time = ParseSrtTimestamp(match.str(2));
                    state = ParseState::Content;
                }
                break;
            }
            case ParseState::Content: {
                content_lines.emplace_back(trimmed);
                break;
            }
        }
    }

    if (state == ParseState::Content && !content_lines.empty()) {
        FTimeSpan line_timestamp = start_time;
        for (const auto& content_line : content_lines) {
            FLyricLine lyric_line;
            lyric_line.role = FLyricTextRole::None;
            lyric_line.text = Trim(content_line);
            if (!lyric_line.text.empty()) {
                grouper.AddLine(line_timestamp, std::move(lyric_line));
            }
        }
    }

    result.groups = grouper.Consume();
    return result;
}

}  // namespace dream_lyric_parser

