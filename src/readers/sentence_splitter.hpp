#pragma once

#include <optional>
#include <string>

#include "reader.hpp"

std::optional<std::string> read_sentence(ReaderState& state);
