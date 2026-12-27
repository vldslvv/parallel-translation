#pragma once

#include <expected>
#include <string>

#include "formatters/formatter.hpp"
#include "graph/text_translation/types.hpp"

std::expected<TextSink, int> txt_writer(const std::string& path, Formatter format);
std::expected<TextSink, int> pdf_writer(const std::string& path);
