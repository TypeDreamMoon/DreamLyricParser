// DreamLyricParser - Parser factory
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_Interface.hpp"

#include "DreamLyricParser/Parser_Ass.hpp"
#include "DreamLyricParser/Parser_Lrc.hpp"
#include "DreamLyricParser/Parser_Srt.hpp"

namespace dream_lyric_parser {

// 显式实现虚析构函数，确保在 DLL 中正确释放
FParserLyric::~FParserLyric() = default;

std::unique_ptr<FParserLyric> CreateParser(FParserFormat format) {
    switch (format) {
        case FParserFormat::LrcLineByLine:
            return std::make_unique<FParserLrcLineByLine>();
        case FParserFormat::LrcWordByWord:
            return std::make_unique<FParserLrcWordByWord>();
        case FParserFormat::LrcEsLyric:
            return std::make_unique<FParserLrcEsLyric>();
        case FParserFormat::Srt:
            return std::make_unique<FParserSrt>();
        case FParserFormat::Ass:
            return std::make_unique<FParserAss>();
    }
    return nullptr;
}

}  // namespace dream_lyric_parser


