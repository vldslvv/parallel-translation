#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "graph/graph.hpp"
#include "graph/types.hpp"

namespace {

struct GraphInput {
    std::vector<std::unique_ptr<Vertex>> vertices;
    std::vector<Edge> edges;

    // Each character names one vertex. Edge indices distinguish vertices with the same name.
    GraphInput(std::string_view names,
               std::initializer_list<std::pair<std::size_t, std::size_t>> connections = {}) {
        for (char name : names) {
            vertices.push_back(
                std::make_unique<Vertex>(std::string(1, name), TransformBehaviour{}));
        }
        for (auto [from, to] : connections) {
            edges.push_back({vertices.at(from).get(), vertices.at(to).get()});
        }
    }

    Graph build() { return construct(std::move(vertices), edges); }
};

void check_graph(GraphInput input) {
    std::vector<Vertex*> original;
    original.reserve(input.vertices.size());
    for (const auto& vertex : input.vertices) {
        original.push_back(vertex.get());
    }

    const auto graph = input.build();
    const auto& order = graph.topological_order;
    REQUIRE(graph.vertices.size() == original.size());
    REQUIRE(order.size() == original.size());

    for (auto* vertex : original) {
        REQUIRE(std::ranges::count(graph.vertices, vertex, &std::unique_ptr<Vertex>::get) == 1);
        REQUIRE(std::ranges::count(order, vertex) == 1);
        CAPTURE(vertex->name);
        CHECK(std::ssize(vertex->parents) == std::ranges::count(input.edges, vertex, &Edge::to));
        CHECK(std::ssize(vertex->children) == std::ranges::count(input.edges, vertex, &Edge::from));
    }

    for (auto [from, to] : input.edges) {
        CAPTURE(from->name, to->name);
        CHECK(std::ranges::count(from->children, to) == 1);
        CHECK(std::ranges::count(to->parents, from) == 1);
        CHECK(std::ranges::find(order, from) < std::ranges::find(order, to));
    }
}

void check_cycle(GraphInput input) {
    try {
        input.build();
        FAIL("Construction accepted a cycle");
    } catch (const std::logic_error& error) {
        CHECK_FALSE(std::string_view(error.what()).empty());
    }
}

} // namespace

TEST_CASE("construct accepts an empty graph", "[graph]") { check_graph({""}); }

TEST_CASE("construct includes a single vertex", "[graph]") { check_graph({"A"}); }

TEST_CASE("construct includes multiple isolated vertices", "[graph]") { check_graph({"ABC"}); }

TEST_CASE("construct orders a chain stored in reverse", "[graph]") {
    check_graph({"CBA", {{2, 1}, {1, 0}}});
}

TEST_CASE("construct connects one parent to multiple children", "[graph]") {
    check_graph({"ABC", {{0, 1}, {0, 2}}});
}

TEST_CASE("construct connects multiple parents to one child", "[graph]") {
    check_graph({"ABC", {{0, 2}, {1, 2}}});
}

TEST_CASE("construct orders both branches of a diamond before their join", "[graph]") {
    check_graph({"DCBA", {{3, 1}, {3, 2}, {1, 0}, {2, 0}}});
}

TEST_CASE("construct includes disjoint components", "[graph]") {
    check_graph({"BADC", {{1, 0}, {3, 2}}});
}

TEST_CASE("construct includes disjoint components and isolated vertices", "[graph]") {
    check_graph({"BADCE", {{1, 0}, {3, 2}}});
}

TEST_CASE("construct orders independent inputs that converge along unequal paths", "[graph]") {
    check_graph({"CABD", {{1, 0}, {2, 3}, {3, 0}}});
}

TEST_CASE("construct rejects a self-loop", "[graph][cycle]") { check_cycle({"A", {{0, 0}}}); }

TEST_CASE("construct rejects a two-vertex cycle", "[graph][cycle]") {
    check_cycle({"AB", {{0, 1}, {1, 0}}});
}

TEST_CASE("construct rejects a multi-vertex cycle", "[graph][cycle]") {
    check_cycle({"ABC", {{0, 1}, {1, 2}, {2, 0}}});
}

TEST_CASE("construct rejects a cycle with upstream and downstream vertices", "[graph][cycle]") {
    check_cycle({"ABCDEF", {{5, 2}, {2, 3}, {3, 4}, {4, 2}, {4, 1}, {1, 0}}});
}

TEST_CASE("construct rejects a cycle in one disjoint component", "[graph][cycle]") {
    check_cycle({"ABCD", {{0, 1}, {2, 3}, {3, 2}}});
}

TEST_CASE("construct rejects a null owned vertex", "[graph][invalid]") {
    GraphInput input{"A"};
    input.vertices.push_back(nullptr);
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}

TEST_CASE("construct rejects a null source", "[graph][invalid]") {
    GraphInput input{"A"};
    input.edges.push_back({nullptr, input.vertices[0].get()});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}

TEST_CASE("construct rejects a null destination", "[graph][invalid]") {
    GraphInput input{"A"};
    input.edges.push_back({input.vertices[0].get(), nullptr});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}

TEST_CASE("construct rejects two null endpoints", "[graph][invalid]") {
    GraphInput input{"A"};
    input.edges.push_back({nullptr, nullptr});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}

TEST_CASE("construct rejects a source outside the graph", "[graph][invalid]") {
    GraphInput input{"A"};
    Vertex external{"A", TransformBehaviour{}};
    input.edges.push_back({&external, input.vertices[0].get()});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
    CHECK(external.children.empty());
}

TEST_CASE("construct rejects a destination outside the graph", "[graph][invalid]") {
    GraphInput input{"A"};
    Vertex external{"A", TransformBehaviour{}};
    input.edges.push_back({input.vertices[0].get(), &external});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
    CHECK(external.parents.empty());
}

TEST_CASE("construct rejects two endpoints outside the graph", "[graph][invalid]") {
    GraphInput input{"A"};
    Vertex from{"B", TransformBehaviour{}};
    Vertex to{"C", TransformBehaviour{}};
    input.edges.push_back({&from, &to});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
    CHECK(from.children.empty());
    CHECK(to.parents.empty());
}

TEST_CASE("construct rejects edges with an empty vertex collection", "[graph][invalid]") {
    GraphInput input{""};
    Vertex from{"A", TransformBehaviour{}};
    Vertex to{"B", TransformBehaviour{}};
    input.edges.push_back({&from, &to});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
    CHECK(from.children.empty());
    CHECK(to.parents.empty());
}

TEST_CASE("construct rejects an invalid edge after valid edges without modifying external vertices",
          "[graph][invalid]") {
    GraphInput input{"ABC", {{0, 1}, {1, 2}}};
    Vertex external{"D", TransformBehaviour{}};
    input.edges.push_back({input.vertices[2].get(), &external});
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
    CHECK(external.parents.empty());
    CHECK(external.children.empty());
}

TEST_CASE("construct rejects duplicate edges", "[graph][invalid]") {
    GraphInput input{"AB", {{0, 1}, {0, 1}}};
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}

TEST_CASE("construct distinguishes vertices with identical names", "[graph]") {
    check_graph({"AA", {{1, 0}}});
}

TEST_CASE("construct rejects vertices with pre-existing connections", "[graph][invalid]") {
    GraphInput input{"AB"};
    auto* a = input.vertices[0].get();
    auto* b = input.vertices[1].get();
    SECTION("existing parent") { b->parents.push_back(a); }
    SECTION("existing child") { a->children.push_back(b); }
    SECTION("existing edge") {
        a->children.push_back(b);
        b->parents.push_back(a);
    }
    CHECK_THROWS_AS(input.build(), std::invalid_argument);
}
