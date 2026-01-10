#pragma once

#include "DreamLyricParser/Export.hpp"
#include "DreamLyricParser/Parser.hpp"

namespace dream_lyric_parser::parser
{
    class DREAMLYRICPARSER_API FParser_ESLyric : public IParserLyric
    {
    public:
        bool CanParse(const FLyricString& content) const override;
        FParsedLyric Parse(const FLyricString& content, const FParserOptions& options) const override;
    };
}
