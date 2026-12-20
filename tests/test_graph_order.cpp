#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <string>

#include "graph/order.hpp"
#include "graph/types.hpp"

namespace {

struct Edge {
    std::size_t parent;
    std::size_t child;
};

Graph make_graph(std::size_t vertex_count, std::initializer_list<Edge> edges) {
    Graph graph;
    for (std::size_t i = 0; i < vertex_count; ++i)
        graph.vertices.push_back(std::make_unique<Vertex>(std::to_string(i), TransformBehaviour{}));

    for (auto [from, to] : edges) {
        auto* parent = graph.vertices.at(from).get();
        auto* child = graph.vertices.at(to).get();
        parent->children.push_back(child);
        child->parents.push_back(parent);
    }
    return graph;
}

void check_order(std::size_t vertex_count, std::initializer_list<Edge> edges) {
    const auto graph = make_graph(vertex_count, edges);
    const auto order = topological_sort(graph.vertices);
    REQUIRE(order.has_value());
    REQUIRE(order->size() == vertex_count);

    for (const auto& vertex : graph.vertices) {
        CAPTURE(vertex->name);
        REQUIRE(std::ranges::count(*order, vertex.get()) == 1);
    }

    // Independent vertices can appear in either order.
    for (auto [from, to] : edges) {
        const auto* parent = graph.vertices.at(from).get();
        const auto* child = graph.vertices.at(to).get();
        CAPTURE(parent->name, child->name);
        CHECK(std::ranges::find(*order, parent) < std::ranges::find(*order, child));
    }
}

void check_cycle(std::size_t vertex_count, std::initializer_list<Edge> edges) {
    const auto graph = make_graph(vertex_count, edges);
    const auto order = topological_sort(graph.vertices);
    REQUIRE_FALSE(order.has_value());
    CHECK_FALSE(order.error().empty());
}

} // namespace

TEST_CASE("a vertex owns its supplied name", "[graph][vertex]") {
    std::string name = "Translate text";
    const Vertex vertex{name, TransformBehaviour{}};
    name = "Write output";
    CHECK(vertex.name == "Translate text");
}

TEST_CASE("topological sort accepts an empty graph", "[graph][order]") { check_order(0, {}); }

TEST_CASE("topological sort includes a single vertex", "[graph][order]") { check_order(1, {}); }

TEST_CASE("topological sort orders a chain stored in reverse", "[graph][order]") {
    check_order(3, {{2, 1}, {1, 0}});
}

TEST_CASE("topological sort waits for both branches of a diamond", "[graph][order]") {
    check_order(4, {{3, 1}, {3, 2}, {1, 0}, {2, 0}});
}

TEST_CASE("topological sort handles multiple independent inputs", "[graph][order]") {
    check_order(5, {{1, 0}, {4, 3}, {3, 2}, {2, 0}});
}

TEST_CASE("topological sort includes disconnected components and isolated vertices",
          "[graph][order]") {
    check_order(5, {{1, 0}, {3, 2}});
}

TEST_CASE("topological sort rejects a self-loop", "[graph][order]") { check_cycle(1, {{0, 0}}); }

TEST_CASE("topological sort rejects a cycle", "[graph][order]") {
    check_cycle(3, {{0, 1}, {1, 2}, {2, 0}});
}

TEST_CASE("topological sort rejects a cycle with downstream vertices", "[graph][order]") {
    // Vertex 5 can be processed, but the cycle blocks both 1 and 0.
    check_cycle(6, {{5, 2}, {2, 3}, {3, 4}, {4, 2}, {4, 1}, {1, 0}});
}
