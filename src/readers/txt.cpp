#include "reader.hpp"

#include <fstream>
#include <optional>
#include <string>
#include <utility>

ReaderState txt_reader(const std::string& path) {
    std::ifstream file{path};
    if (!file) {
        throw TextReadError("cannot open file: " + path);
    }

    return ReaderState{
        [file = std::move(file), path] mutable -> std::optional<std::string> {
            std::string line;
            if (!std::getline(file, line)) {
                if (file.bad() || !file.eof()) {
                    throw TextReadError("cannot read file: " + path);
                }
                return std::nullopt;
            }
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            line += line.empty() ? "\n\n" : "\n";
            return line;
        },
        {},
    };
}
