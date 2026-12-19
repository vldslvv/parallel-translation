#pragma once

#include "graph/types.hpp"
#include <expected>
#include <string>
#include <vector>

std::expected<std::vector<Vertex*>, std::string> topological_sort(const Graph& graph);
