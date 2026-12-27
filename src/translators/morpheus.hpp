#pragma once
#include "graph/text_translation/types.hpp"

// render_breves: when true, short vowels are marked with a breve (ă ĕ ĭ ŏ ŭ)
TextTransform make_morpheus_macron_translator(bool render_breves = false);
