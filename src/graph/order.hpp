#pragma once

#include "graph/types.hpp"
#include <expected>
#include <memory>
#include <string>
#include <vector>

std::expected<std::vector<Vertex*>, std::string>
topological_sort(const std::vector<std::unique_ptr<Vertex>>& vertices);
