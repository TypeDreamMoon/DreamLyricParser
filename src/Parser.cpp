#include "DreamLyricParser/Parser.hpp"

#include "DreamLyricParser/Parsers/Parser_LRC.hpp"
#include "DreamLyricParser/Parsers/Parser_ESLyric.hpp"
#include "DreamLyricParser/Parsers/Parser_YRC.hpp"
#include "DreamLyricParser/Parsers/Parser_QRC.hpp"
#include "DreamLyricParser/Parsers/Parser_LYS.hpp"

using namespace dream_lyric_parser;
using namespace dream_lyric_parser::parser;

#define MAKE_PARSER(FileType, ParserType)       \
    case EParserFileFormat::FileType:           \
    {                                           \
        return std::make_unique<ParserType>();  \
    }

std::unique_ptr<IParserLyric> FParserFactory::CreateParser(EParserFileFormat file_format, EParserLrcFormat lrc_format)
{
    switch (file_format)
    {
    MAKE_PARSER(LRC, Parser_LRC)
    MAKE_PARSER(ESLyric, Parser_ESLyric)
    MAKE_PARSER(YRC, Parser_YRC)
    MAKE_PARSER(QRC, Parser_QRC)
    MAKE_PARSER(LYS, Parser_LYS)
    // MAKE_PARSER(ASS, FParser_ASS)
    // MAKE_PARSER(TTML, FParser_TTML)
    // MAKE_PARSER(DMPUL, FParser_DMPUL)
    default:
        return nullptr;
    }
}
