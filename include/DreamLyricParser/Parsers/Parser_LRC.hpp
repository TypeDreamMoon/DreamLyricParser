#pragma once

#include "DreamLyricParser/Export.hpp"
#include "DreamLyricParser/Parser.hpp"

namespace dream_lyric_parser::parser
{
    class DREAMLYRICPARSER_API FParser_LRC : public IParserLyric
    {
    public:
        void SetParserFormat(EParserLrcFormat format);

        [[nodiscard]] bool CanParse(const FLyricString& content) const override;
        [[nodiscard]] FParsedLyric Parse(const FLyricString& content, const FParserOptions& options) const override;
    };
}
