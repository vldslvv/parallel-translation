#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "graph/generic/execution.hpp"
#include "graph/generic/graph.hpp"
#include "graph/generic/types.hpp"
#include "graph/text_translation/types.hpp"
#include "readers/reader.hpp"
#include "readers/sentence_splitter.hpp"

TEST_CASE("text input reads one sentence per tick", "[graph][reader]") {
    int reads = 0;
    bool fail = false;
    ReaderState reader{
        [&] -> std::optional<std::string> {
            switch (++reads) {
            case 1:
                return "First. Second! Last";
            case 2:
                return " sentence";
            default:
                if (fail)
                    throw TextReadError("read failed");
                return std::nullopt;
            }
        },
        {},
    };

    std::vector<std::unique_ptr<TextVertex>> vertices;
    auto* in = vertices
                   .emplace_back(std::make_unique<TextVertex>(
                       "input", TextInput{read_sentence, std::move(reader)}))
                   .get();
    auto* out =
        vertices
            .emplace_back(std::make_unique<TextVertex>(
                "output", TextSink{[](auto values) { return std::move(values.at(0)); }, {}}))
            .get();
    TextGraph graph = construct(std::move(vertices), {{in, out}});
    GraphState state{};
    GraphParallelState parallel_state{graph, state, 1};
    auto pull = [&] {
        auto results = advance_graph(graph, state, parallel_state, {out});
        return std::get<std::string>(std::get<Tick<TextOutput>>(results.at(0)).data);
    };

    CHECK(reads == 0);
    CHECK(pull() == "First.");
    CHECK(pull() == "Second!");
    CHECK(reads == 1);

    SECTION("EOF flushes a partial sentence exactly once") {
        CHECK(pull() == "Last sentence");
        CHECK(std::holds_alternative<Exhausted>(
            advance_graph(graph, state, parallel_state, {out}).at(0)));
        CHECK(std::holds_alternative<Exhausted>(
            advance_graph(graph, state, parallel_state, {out}).at(0)));
        CHECK(state.next_tick == 3);
    }
    SECTION("a read failure does not emit a partial sentence") {
        fail = true;
        CHECK_THROWS_MATCHES(pull(), TextReadError, Catch::Matchers::Message("read failed"));
        CHECK(state.next_tick == 2);
    }
    CHECK(reads == 3);
}
