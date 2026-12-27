#include "reader.hpp"

#include <memory>
#include <optional>
#include <poppler/cpp/poppler-document.h>
#include <poppler/cpp/poppler-page.h>
#include <string>
#include <utility>

ReaderState pdf_reader(const std::string& path) {
    auto document = std::unique_ptr<poppler::document>(poppler::document::load_from_file(path));
    if (!document) {
        throw TextReadError("cannot open file: " + path);
    }

    return ReaderState{
        [document = std::move(document), index = 0] mutable -> std::optional<std::string> {
            if (index == document->pages()) {
                return std::nullopt;
            }
            auto page = std::unique_ptr<poppler::page>(document->create_page(index));
            if (!page) {
                throw TextReadError("cannot read PDF page " + std::to_string(index + 1));
            }
            ++index;
            auto bytes = page->text().to_utf8();
            // Poppler's page separator would otherwise become part of the next sentence.
            if (!bytes.empty() && bytes.back() == '\f')
                bytes.pop_back();
            return std::string(bytes.begin(), bytes.end());
        },
        {},
    };
}
