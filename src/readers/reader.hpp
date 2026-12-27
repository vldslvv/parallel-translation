#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

struct ReaderState {
    std::move_only_function<std::optional<std::string>()> next_chunk;
    std::string chunk;
    std::size_t offset = 0;
};

struct TextReadError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

ReaderState txt_reader(const std::string& path);
ReaderState pdf_reader(const std::string& path);
