#include "formatters/formatter.hpp"
#include "graph/text_translation/types.hpp"
#include "writer.hpp"

#include <expected>
#include <fstream>
#include <spdlog/spdlog.h>
#include <string>
#include <utility>

#include "common/exit_codes.hpp"

std::expected<TextSink, int> txt_writer(const std::string& path, Formatter format) {
    std::ofstream file{path};
    if (!file) {
        spdlog::error("cannot open output file: {}", path);
        return std::unexpected(exit_code::output_error);
    }
    spdlog::debug("opened {} for writing", path);

    auto write = [file = std::move(file), path,
                  format = std::move(format)](const auto& inputs) mutable {
        file << format(inputs.at(0), inputs.at(1));
        if (!file) {
            spdlog::error("failed to write to: {}", path);
            return exit_code::output_error;
        }
        return exit_code::success;
    };
    return TextSink{std::move(write), {}};
}
