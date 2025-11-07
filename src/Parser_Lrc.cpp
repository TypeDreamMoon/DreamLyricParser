// DreamLyricParser - LRC parser implementations
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_Lrc.hpp"
#include "DreamLyricParser/DreamLyricParserConstant.hpp"
#include "DreamLyricParser/Utils.hpp"

#include <map>
#include <regex>
#include <sstream>
#include <utility>
#include <vector>

namespace dream_lyric_parser {

using namespace constants;
using namespace utils;

namespace {

bool IsMetadataLine(const std::string& line, std::string& key, std::string& value) {
    if (line.size() < 5 || line.front() != '[' || line.back() != ']') {
        return false;
    }
    const auto colon_pos = line.find(METADATA_SEPARATOR);
    if (colon_pos == std::string::npos || colon_pos < 2) {
        return false;
    }
    key = Trim(line.substr(1, colon_pos - 1));
    value = Trim(line.substr(colon_pos + 1, line.size() - colon_pos - 2));
    if (key.empty() || key.length() > 10) {
        return false;
    }
    for (const auto& tag : LRC_METADATA_TAGS) {
        if (key == tag) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> ExtractTimeTags(const std::string& line) {
    static const std::regex time_pattern(LRC_TIME_PATTERN);
    std::vector<std::string> matches;
    std::sregex_iterator begin(line.begin(), line.end(), time_pattern);
    std::sregex_iterator end;
    for (auto it = begin; it != end; ++it) {
        matches.emplace_back(it->str());
    }
    return matches;
}

std::string StripTimeTags(const std::string& line) {
    static const std::regex tag_pattern(LRC_TAG_PATTERN);
    return std::regex_replace(line, tag_pattern, "");
}

std::string StripWordTags(const std::string& text) {
    static const std::regex word_tag(R"(<[^>]+>)");
    return std::regex_replace(text, word_tag, "");
}

void PopulateWordsFromPattern(std::sregex_iterator begin,
                              std::sregex_iterator end,
                              std::vector<FLyricWord>& words,
                              bool include_end_time) {
    for (auto it = begin; it != end; ++it) {
        const auto& match = *it;
        try {
            FLyricWord word;
            if (include_end_time) {
                if (match.size() < 3) {
                    continue;
                }
                word = {Trim(match.str(3)), FTimeSpan::Parse(match.str(1)), FTimeSpan::Parse(match.str(2)), FLyricTextRole::Lyric};
            } else {
                if (match.size() < 2) {
                    continue;
                }
                word = {Trim(match.str(2)), FTimeSpan::Parse(match.str(1)), std::nullopt, FLyricTextRole::Lyric};
            }
            words.emplace_back(std::move(word));
        } catch (...) {
            continue;
        }
    }
}

void PopulateWordsFromInlineTimestamps(const std::string& line, std::vector<FLyricWord>& words) {
    if (line.empty()) {
        return;
    }
    
    static const std::regex inline_pattern(LRC_INLINE_TIMESTAMP_PATTERN);
    std::sregex_iterator begin(line.begin(), line.end(), inline_pattern);
    std::sregex_iterator end;
    
    std::vector<std::pair<FTimeSpan, std::string>> segments;
    segments.reserve(16);
    
    for (auto it = begin; it != end; ++it) {
        const auto& match = *it;
        if (match.size() < 4) {
            continue;
        }
        try {
            std::string minutes = match.str(1);
            if (minutes.length() == 1) {
                minutes = "0" + minutes;
            }
            std::string seconds = match.str(2);
            std::string milliseconds = match.str(3);
            if (milliseconds.length() == 2) {
                milliseconds = milliseconds + "0";
            } else if (milliseconds.length() == 1) {
                milliseconds = milliseconds + "00";
            }
            std::string time_str = "[" + minutes + ":" + seconds + "." + milliseconds + "]";
            FTimeSpan timestamp = FTimeSpan::Parse(time_str);
            std::string text = Trim(match.str(4));
            if (!text.empty()) {
                segments.emplace_back(timestamp, std::move(text));
            }
        } catch (...) {
            continue;
        }
    }
    
    if (segments.empty()) {
        return;
    }
    
    words.reserve(segments.size());
    for (std::size_t i = 0; i < segments.size(); ++i) {
        FLyricWord word;
        word.text = std::move(segments[i].second);
        word.start_time = segments[i].first;
        if (i + 1 < segments.size()) {
            word.end_time = segments[i + 1].first;
        } else {
            int64_t end_ms = segments[i].first.ToTotalMilliseconds() + DEFAULT_WORD_DURATION_MS;
            word.end_time = FTimeSpan::FromTotalMilliseconds(end_ms);
        }
        word.role = FLyricTextRole::Lyric;
        words.emplace_back(std::move(word));
    }
}

std::string ExtractTimestampFromLine(const std::string& line) {
    if (line.empty()) {
        return "";
    }
    static const std::regex time_pattern(LRC_TIME_PATTERN);
    std::smatch match;
    if (std::regex_search(line, match, time_pattern)) {
        if (match.size() < 4) {
            return "";
        }
        std::string minutes = match.str(1);
        if (minutes.length() == 1) {
            minutes = "0" + minutes;
        }
        std::string seconds = match.str(2);
        std::string milliseconds = match.str(3);
        if (milliseconds.length() == 2) {
            milliseconds = milliseconds + "0";
        } else if (milliseconds.length() == 1) {
            milliseconds = milliseconds + "00";
        }
        return minutes + ":" + seconds + "." + milliseconds;
    }
    return "";
}

FParsedLyric ParseCommon(const std::string& content,
                         bool expect_words,
                         bool expect_ranges,
                         const FParserOptions& options) {
    FParsedLyric result;
    FParserTimeGroup grouper(options.grouping);

    if (content.empty()) {
        return result;
    }
    
    std::istringstream stream(content);
    std::string raw_line;

    std::vector<std::string> valid_lines;
    valid_lines.reserve(256);
    std::map<std::string, std::vector<std::string>> lines_by_timestamp;

    while (std::getline(stream, raw_line)) {
        std::string trimmed = Trim(raw_line);
        if (trimmed.empty()) {
            continue;
        }

        std::string key;
        std::string value;
        if (IsMetadataLine(trimmed, key, value)) {
            result.metadata.Set(key, value);
            continue;
        }

        if (!trimmed.empty() && trimmed.front() == '[' && trimmed.find(']') != std::string::npos) {
            valid_lines.emplace_back(std::move(trimmed));
        }
    }

    for (const auto& line : valid_lines) {
        std::string timestamp_key = ExtractTimestampFromLine(line);
        if (!timestamp_key.empty()) {
            lines_by_timestamp[timestamp_key].emplace_back(line);
        }
    }

    for (auto& pair : lines_by_timestamp) {
        const std::string& timestamp_key = pair.first;
        std::vector<std::string>& lines_in_group = pair.second;

        if (lines_in_group.empty()) {
            continue;
        }

        FTimeSpan line_timestamp = FTimeSpan::Parse("[" + timestamp_key + "]");

        for (const auto& group_line : lines_in_group) {
            FLyricLine line;
            line.role = FLyricTextRole::None;

            if (expect_words) {
                static const std::regex word_pattern(LRC_WORD_PATTERN);
                static const std::regex range_pattern(LRC_RANGE_PATTERN);

                std::sregex_iterator word_begin(group_line.begin(), group_line.end(), expect_ranges ? range_pattern : word_pattern);
                std::sregex_iterator word_end;

                if (word_begin != word_end) {
                    if (expect_ranges) {
                        PopulateWordsFromPattern(word_begin, word_end, line.words, true);
                    } else {
                        PopulateWordsFromPattern(word_begin, word_end, line.words, false);
                    }
                } else {
                    PopulateWordsFromInlineTimestamps(group_line, line.words);
                }

                if (!line.words.empty()) {
                    std::string combined;
                    size_t total_size = 0;
                    for (const auto& word : line.words) {
                        total_size += word.text.size() + 1;
                    }
                    combined.reserve(total_size);
                    for (const auto& word : line.words) {
                        if (!combined.empty()) {
                            combined.push_back(' ');
                        }
                        combined.append(word.text);
                    }
                    line.text = Trim(combined);
                } else {
                    line.text = Trim(StripTimeTags(group_line));
                }
            } else {
                line.text = Trim(StripTimeTags(group_line));
            }

            if (!line.text.empty() || !line.words.empty()) {
                grouper.AddLine(line_timestamp, std::move(line));
            }
        }
    }

    result.groups = grouper.Consume();
    return result;
}

bool ContainsWordTags(const std::string& content) {
    return content.find('<') != std::string::npos && content.find('>') != std::string::npos;
}

bool ContainsRangeTags(const std::string& content) {
    static const std::regex range_pattern(R"(<[^>]+>\s*<[^>]+>)");
    return std::regex_search(content, range_pattern);
}

}  // namespace

bool FParserLrcLineByLine::CanParse(const std::string& content) const {
    return content.find('[') != std::string::npos && !ContainsWordTags(content);
}

FParsedLyric FParserLrcLineByLine::Parse(const std::string& content, const FParserOptions& options) const {
    return ParseInternal(content, options);
}

FParsedLyric FParserLrcLineByLine::ParseInternal(const std::string& content, const FParserOptions& options) {
    return ParseCommon(content, false, false, options);
}

bool FParserLrcWordByWord::CanParse(const std::string& content) const {
    if (ContainsWordTags(content) && !ContainsRangeTags(content)) {
        return true;
    }
    static const std::regex inline_time_pattern(R"(\[\d{1,2}:\d{1,2}(?:[.:]\d{1,3})?\].*?\[\d{1,2}:\d{1,2}(?:[.:]\d{1,3})?\])");
    return std::regex_search(content, inline_time_pattern);
}

FParsedLyric FParserLrcWordByWord::Parse(const std::string& content, const FParserOptions& options) const {
    return ParseInternal(content, options);
}

FParsedLyric FParserLrcWordByWord::ParseInternal(const std::string& content, const FParserOptions& options) {
    return ParseCommon(content, true, false, options);
}

bool FParserLrcEsLyric::CanParse(const std::string& content) const {
    return ContainsRangeTags(content);
}

FParsedLyric FParserLrcEsLyric::Parse(const std::string& content, const FParserOptions& options) const {
    return ParseInternal(content, options);
}

FParsedLyric FParserLrcEsLyric::ParseInternal(const std::string& content, const FParserOptions& options) {
    return ParseCommon(content, true, true, options);
}

}  // namespace dream_lyric_parser


