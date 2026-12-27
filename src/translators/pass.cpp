#include "graph/text_translation/types.hpp"
#include "translator.hpp"

#include <utility>

TextTransform make_pass_translator() {
    return TextTransform{[](auto inputs) { return std::move(inputs.at(0)); }};
}
