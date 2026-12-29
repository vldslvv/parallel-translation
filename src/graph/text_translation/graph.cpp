#include "graph/text_translation/graph.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "common/exit_codes.hpp"
#include "graph/generic/execution.hpp"
#include "graph/generic/graph.hpp"
#include "graph/generic/types.hpp"
#include "graph/text_translation/types.hpp"

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
int run_translation_graph(TextInput read,
                          TextTransform postprocess,
                          TextTransform translate,
                          TextSink write,
                          std::size_t parallelism) {
    std::vector<std::unique_ptr<TextVertex>> vertices;
    auto add_vertex = [&](std::string name, auto operation) {
        return vertices
            .emplace_back(std::make_unique<TextVertex>(std::move(name), std::move(operation)))
            .get();
    };

    auto* input = add_vertex("Input", std::move(read));
    auto* original = add_vertex("Postprocess", std::move(postprocess));
    auto* translation = add_vertex("Translate", std::move(translate));
    auto* writer = add_vertex("Write", std::move(write));

    input->has_ordering = true;
    writer->has_ordering = true;

    // Both branches use the raw input. The writer receives the original first.
    const TextEdge input_to_original{.from = input, .to = original};
    const TextEdge input_to_translation{.from = input, .to = translation};
    const TextEdge original_to_writer{.from = original, .to = writer};
    const TextEdge translation_to_writer{.from = translation, .to = writer};

    const std::vector<TextEdge> edges{
        input_to_original,
        input_to_translation,
        original_to_writer,
        translation_to_writer,
    };
    TextGraph graph = construct(std::move(vertices), edges);
    GraphState state{};
    GraphParallelState parallel_state{graph, state, parallelism};

    const std::vector<TextVertex*> outputs{writer};
    while (true) {
        auto results = advance_graph(graph, state, parallel_state, outputs);
        const auto& result = results.front();
        if (std::holds_alternative<Exhausted>(result)) {
            return exit_code::success;
        }
        const auto& tick = std::get<Tick<TextOutput>>(result);
        if (auto rc = std::get<int>(tick.data); rc != exit_code::success) {
            return rc;
        }
    }
}
