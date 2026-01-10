// DreamLyricParser example usage
// SPDX-License-Identifier: MIT

#include <iostream>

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
            return "Unknown";
    }
}

}  // namespace

int main() {
    const std::string lrc_text = R"([
[ar:Dream Artist]
[ti:Dream Song]
[al:Dream Album]
[by:DreamLyricParser]
[00:12.34]Primary lyric line
[00:12.34]Translated lyric line
[00:34.56]<00:34.56>Second <00:35.00>line <00:35.50>word-by-word
[00:56.78]<00:56.78><00:57.10>Third <00:57.10><00:57.44>line <00:57.44><00:57.89>eslyric
])";

    auto parser = CreateParser(FParserFormat::LrcEsLyric);
    if (!parser || !parser->CanParse(lrc_text)) {
        std::cerr << "Parsers cannot handle the provided lyrics." << std::endl;
        return 1;
    }

    FParserOptions options;
    options.grouping.sequence = {FLyricTextRole::Lyric, FLyricTextRole::Translation, FLyricTextRole::Romanization};
    options.grouping.fallback = FLyricTextRole::Translation;

    FParsedLyric parsed = parser->Parse(lrc_text, options);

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

    return 0;
}


