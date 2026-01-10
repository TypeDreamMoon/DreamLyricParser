#include "DreamLyricParser/Parser.hpp"

#include "DreamLyricParser/Parsers/Parser_LRC.hpp"
#include "DreamLyricParser/Parsers/Parser_ESLyric.hpp"
#include "DreamLyricParser/Parsers/Parser_YRC.hpp"
#include "DreamLyricParser/Parsers/Parser_QRC.hpp"
#include "DreamLyricParser/Parsers/Parser_LYS.hpp"
#include "DreamLyricParser/Parsers/Parser_ASS.hpp"
#include "DreamLyricParser/Parsers/Parser_TTML.hpp"
#include "DreamLyricParser/Parsers/Parser_DMPUL.hpp"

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
    case EParserFileFormat::LRC:
        {
            std::unique_ptr<FParser_LRC> parser = std::make_unique<FParser_LRC>();
            parser->SetParserFormat(lrc_format);
            return parser;
        }
    MAKE_PARSER(ESLyric, FParser_ESLyric)
    MAKE_PARSER(YRC, FParser_YRC)
    MAKE_PARSER(QRC, FParser_QRC)
    MAKE_PARSER(LYS, FParser_LYS)
    MAKE_PARSER(ASS, FParser_ASS)
    MAKE_PARSER(TTML, FParser_TTML)
    MAKE_PARSER(DMPUL, FParser_DMPUL)
    default:
        return nullptr;
    }
}
