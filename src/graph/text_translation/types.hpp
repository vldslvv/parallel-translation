#pragma once

#include <cstddef>
#include <string>
#include <variant>

#include "graph/generic/types.hpp"
#include "readers/reader.hpp"

using TextOutput = std::variant<bool, std::string, std::size_t, int>;
using TextVertex = Vertex<ReaderState, std::string, TextOutput>;
using TextEdge = Edge<ReaderState, std::string, TextOutput>;
using TextGraph = Graph<ReaderState, std::string, TextOutput>;
using TextInput = InputOperation<ReaderState, std::string>;
using TextTransform = TransformOperation<std::string>;
using TextSink = OutputOperation<std::string, TextOutput>;
