#pragma once

#include <cstddef>

#include "graph/text_translation/types.hpp"

int run_translation_graph(TextInput read,
                          TextTransform postprocess,
                          TextTransform translate,
                          TextSink write,
                          std::size_t parallelism);
