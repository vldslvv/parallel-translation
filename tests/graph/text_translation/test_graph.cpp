#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/exit_codes.hpp"
#include "graph/text_translation/graph.hpp"
#include "graph/text_translation/types.hpp"
#include "readers/reader.hpp"

TEST_CASE("translation graph joins independent branches and stops on writer failure", "[graph]") {
    int reads = 0;
    TextInput read{
        [&](ReaderState&) -> std::optional<std::string> {
            if (++reads == 1)
                return "Salve.";
            return std::nullopt;
        },
        {},
    };
    TextTransform postprocess{[](auto inputs) { return "original: " + inputs.at(0); }};
    TextTransform translate{[](auto inputs) { return "translation: " + inputs.at(0); }};
    TextSink write{
        [](auto inputs) {
            CHECK(inputs == std::vector<std::string>{"original: Salve.", "translation: Salve."});
            return exit_code::output_error;
        },
        {},
    };

    const int result = run_translation_graph(std::move(read), std::move(postprocess),
                                             std::move(translate), std::move(write), 1);
    CHECK(result == exit_code::output_error);
    CHECK(reads == 1);
}
