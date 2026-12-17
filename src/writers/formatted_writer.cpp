#include "writers/formatted_writer.hpp"

#include <spdlog/spdlog.h>
#include <string_view>

#include "common/exit_codes.hpp"
#include "formatters/formatter.hpp"
#include "writers/writer.hpp"

FormattedWriter make_formatted_writer(StreamWriter& writer, const Formatter& format) {
    return [&writer, format](std::string_view original, std::string_view translation) -> int {
        auto out = format(original, translation);
        if (auto r = writer.write(out); !r) {
            spdlog::error("{}", r.error());
            return exit_code::output_error;
        }
        return exit_code::success;
    };
}
