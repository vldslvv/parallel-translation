#include "common/tokenizer.hpp"
#include "graph/text_translation/types.hpp"
#include "translator.hpp"
#include <string>

TextTransform make_stub_translator() {
    return TextTransform{
        [](const auto& inputs) {
            std::string result;
            for (const auto& token : tokenize(inputs.at(0)))
                result += (token.kind == TokenKind::Word) ? "Stub" : token.text;
            return result;
        },
    };
}
