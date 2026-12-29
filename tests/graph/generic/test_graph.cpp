#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <future>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "graph/generic/execution.hpp"
#include "graph/generic/graph.hpp"
#include "graph/generic/types.hpp"

namespace {

using TestVertex = Vertex<std::string_view, std::string, bool>;
using TestStep = OrderedVertex<std::string_view, std::string, bool>;
using TestEdge = Edge<std::string_view, std::string, bool>;
using TestGraph = Graph<std::string_view, std::string, bool>;
using TestTransform = TransformOperation<std::string>;
using Vertices = std::vector<std::unique_ptr<TestVertex>>;
using Connections = std::initializer_list<std::pair<std::size_t, std::size_t>>;

// Each character names one vertex. Edge indices distinguish vertices with the same name.
Vertices make_vertices(std::string_view names) {
    Vertices vertices;
    vertices.reserve(names.size());
    for (char name : names) {
        vertices.push_back(std::make_unique<TestVertex>(std::string(1, name), TestTransform{}));
    }
    return vertices;
}

std::vector<TestEdge> make_edges(const Vertices& vertices, Connections connections) {
    std::vector<TestEdge> edges;
    edges.reserve(connections.size());
    for (auto [from, to] : connections) {
        edges.push_back({vertices.at(from).get(), vertices.at(to).get()});
    }
    return edges;
}

std::vector<TestVertex*> vertex_pointers(const Vertices& vertices) {
    std::vector<TestVertex*> original;
    original.reserve(vertices.size());
    for (const auto& vertex : vertices) {
        original.push_back(vertex.get());
    }
    return original;
}

void check_graph(const TestGraph& graph,
                 const std::vector<TestVertex*>& original,
                 const std::vector<TestEdge>& edges) {
    const auto& order = graph.topological_order;
    REQUIRE(graph.vertices.size() == original.size());
    REQUIRE(order.size() == original.size());

    for (auto* vertex : original) {
        REQUIRE(std::ranges::count(graph.vertices, vertex, &std::unique_ptr<TestVertex>::get) == 1);
        REQUIRE(std::ranges::count(order, vertex, &TestStep::vertex) == 1);
        CAPTURE(vertex->name);
        CHECK(std::ssize(vertex->parents) == std::ranges::count(edges, vertex, &TestEdge::to));
        CHECK(std::ssize(vertex->children) == std::ranges::count(edges, vertex, &TestEdge::from));

        const auto last_child = std::ranges::find_last_if(order, [vertex](const auto& step) {
            return std::ranges::contains(vertex->children, step.vertex);
        });
        for (auto it = order.begin(); it != order.end(); ++it) {
            const auto expected = it == last_child.begin() ? 1 : 0;
            CHECK(std::ranges::count(it->release_parents, vertex) == expected);
        }
    }

    for (auto [from, to] : edges) {
        CAPTURE(from->name, to->name);
        CHECK(std::ranges::count(from->children, to) == 1);
        CHECK(std::ranges::count(to->parents, from) == 1);
        CHECK(std::ranges::find(order, from, &TestStep::vertex) <
              std::ranges::find(order, to, &TestStep::vertex));
    }
}

} // namespace

TEST_CASE("construct accepts an empty graph", "[graph]") {
    const auto graph = construct<std::string_view, std::string, bool>({}, {});

    CHECK(graph.vertices.empty());
    CHECK(graph.topological_order.empty());
}

TEST_CASE("construct orders a graph with integer data", "[graph]") {
    using IntVertex = Vertex<int, int, int>;
    std::vector<std::unique_ptr<IntVertex>> vertices;
    vertices.push_back(std::make_unique<IntVertex>("out", OutputOperation<int, int>{}));
    vertices.push_back(std::make_unique<IntVertex>("in", InputOperation<int, int>{}));
    auto* out = vertices[0].get();
    auto* in = vertices[1].get();

    const auto graph = construct(std::move(vertices), {{in, out}});

    REQUIRE(graph.topological_order.size() == 2);
    CHECK(graph.topological_order[0].vertex == in);
    CHECK(graph.topological_order[1].vertex == out);
}

TEST_CASE("construct includes a single vertex", "[graph]") {
    auto vertices = make_vertices("A");
    const auto original = vertex_pointers(vertices);

    const auto graph = construct(std::move(vertices), {});

    check_graph(graph, original, {});
}

TEST_CASE("construct includes multiple isolated vertices", "[graph]") {
    auto vertices = make_vertices("ABC");
    const auto original = vertex_pointers(vertices);

    const auto graph = construct(std::move(vertices), {});

    check_graph(graph, original, {});
}

TEST_CASE("construct orders a chain stored in reverse", "[graph]") {
    auto vertices = make_vertices("CBA");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{2, 1}, {1, 0}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct connects one parent to multiple children", "[graph]") {
    auto vertices = make_vertices("ABC");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{0, 1}, {0, 2}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct connects multiple parents to one child", "[graph]") {
    auto vertices = make_vertices("ABC");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{0, 2}, {1, 2}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct orders both branches of a diamond before their join", "[graph]") {
    auto vertices = make_vertices("DCBA");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{3, 1}, {3, 2}, {1, 0}, {2, 0}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct includes disjoint components", "[graph]") {
    auto vertices = make_vertices("BADC");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{1, 0}, {3, 2}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct includes disjoint components and isolated vertices", "[graph]") {
    auto vertices = make_vertices("BADCE");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{1, 0}, {3, 2}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct orders independent inputs that converge along unequal paths", "[graph]") {
    auto vertices = make_vertices("CABD");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{1, 0}, {2, 3}, {3, 0}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct rejects a self-loop", "[graph][cycle]") {
    auto vertices = make_vertices("A");
    const auto edges = make_edges(vertices, {{0, 0}});

    CHECK_THROWS_MATCHES(construct(std::move(vertices), edges), std::logic_error,
                         !Catch::Matchers::Message(""));
}

TEST_CASE("construct rejects a two-vertex cycle", "[graph][cycle]") {
    auto vertices = make_vertices("AB");
    const auto edges = make_edges(vertices, {{0, 1}, {1, 0}});

    CHECK_THROWS_MATCHES(construct(std::move(vertices), edges), std::logic_error,
                         !Catch::Matchers::Message(""));
}

TEST_CASE("construct rejects a multi-vertex cycle", "[graph][cycle]") {
    auto vertices = make_vertices("ABC");
    const auto edges = make_edges(vertices, {{0, 1}, {1, 2}, {2, 0}});

    CHECK_THROWS_MATCHES(construct(std::move(vertices), edges), std::logic_error,
                         !Catch::Matchers::Message(""));
}

TEST_CASE("construct rejects a cycle with upstream and downstream vertices", "[graph][cycle]") {
    auto vertices = make_vertices("ABCDEF");
    const auto edges = make_edges(vertices, {{5, 2}, {2, 3}, {3, 4}, {4, 2}, {4, 1}, {1, 0}});

    CHECK_THROWS_MATCHES(construct(std::move(vertices), edges), std::logic_error,
                         !Catch::Matchers::Message(""));
}

TEST_CASE("construct rejects a cycle in one disjoint component", "[graph][cycle]") {
    auto vertices = make_vertices("ABCD");
    const auto edges = make_edges(vertices, {{0, 1}, {2, 3}, {3, 2}});

    CHECK_THROWS_MATCHES(construct(std::move(vertices), edges), std::logic_error,
                         !Catch::Matchers::Message(""));
}

TEST_CASE("construct rejects a null owned vertex", "[graph][invalid]") {
    auto vertices = make_vertices("A");
    vertices.push_back(nullptr);
    CHECK_THROWS_AS(construct(std::move(vertices), {}), std::invalid_argument);
}

TEST_CASE("advance_graph pulls requested outputs in order", "[graph][advance_graph]") {
    using Sink = OutputOperation<std::string, bool>;
    auto vertices = make_vertices("ITAB");
    auto* a = vertices[2].get();
    auto* b = vertices[3].get();
    int reads = 0;
    auto read = [&](std::string_view& input) -> std::optional<std::string> {
        ++reads;
        if (input.empty()) {
            return std::nullopt;
        }
        std::string value{input.front()};
        input.remove_prefix(1);
        return value;
    };
    vertices[0]->operation = InputOperation<std::string_view, std::string>{read, "ab"};
    vertices[1]->operation = TestTransform{[](auto values) { return values.at(0) + "!"; }};
    a->operation = Sink{[](auto values) { return values.at(0) == "a!"; }};
    b->operation = Sink{[](auto values) { return values.at(0) == "b!"; }};
    const auto edges = make_edges(vertices, {{0, 1}, {1, 2}, {1, 3}});
    auto graph = construct(std::move(vertices), edges);
    GraphState state{};

    auto check_tick = [](const GraphPull<bool>& result, Counter id, bool value) {
        const auto& tick = std::get<Tick<bool>>(result);
        CHECK(tick.id == id);
        CHECK(tick.data == value);
    };

    SECTION("parallel state initializes ordered gates before the first pull") {
        state.next_tick = 7;
        b->has_ordering = true;
        GraphParallelState parallel_state{graph, state, 1};
        REQUIRE(parallel_state.gates.size() == 1);
        CHECK(parallel_state.gates.at(b) == state.next_tick);
        CHECK_THROWS_AS(GraphParallelState(graph, state, 0), std::invalid_argument);
    }

    SECTION("an empty request does not advance the graph") {
        GraphParallelState parallel_state{graph, state, 1};
        CHECK(advance_graph(graph, state, parallel_state, {}).empty());
        CHECK(reads == 0);
        CHECK(state.next_tick == 0);
    }

    SECTION("multiple outputs share one tick and follow request order") {
        GraphParallelState parallel_state{graph, state, 1};
        const auto results = advance_graph(graph, state, parallel_state, {b, a});
        REQUIRE(results.size() == 2);
        check_tick(results[0], 0, false);
        check_tick(results[1], 0, true);
        CHECK(state.next_tick == 1);
    }

    SECTION("cached outputs drain in FIFO order even after exhaustion") {
        GraphParallelState parallel_state{graph, state, 1};
        check_tick(advance_graph(graph, state, parallel_state, {a}).at(0), 0, true);
        check_tick(advance_graph(graph, state, parallel_state, {a}).at(0), 1, false);
        check_tick(advance_graph(graph, state, parallel_state, {b}).at(0), 0, false);
        CHECK(reads == 2);

        const auto mixed = advance_graph(graph, state, parallel_state, {a, b});
        REQUIRE(mixed.size() == 2);
        CHECK(std::holds_alternative<Exhausted>(mixed[0]));
        check_tick(mixed[1], 1, true);

        const auto drained = advance_graph(graph, state, parallel_state, {a, b});
        REQUIRE(drained.size() == 2);
        CHECK(std::holds_alternative<Exhausted>(drained[0]));
        CHECK(std::holds_alternative<Exhausted>(drained[1]));
        CHECK(reads == 3);
        CHECK(state.next_tick == 2);
    }

    SECTION("parallel ticks wait for ordered vertices and drain after EOF") {
        graph.vertices[0]->has_ordering = true;
        b->has_ordering = true;
        std::promise<void> second;
        auto ready = second.get_future().share();
        graph.vertices[1]->operation = TestTransform{
            [ready](auto values) {
                if (values.at(0) == "a" &&
                    ready.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
                    throw std::runtime_error("second tick did not run concurrently");
                }
                return values.at(0);
            },
        };
        a->operation = Sink{
            [signal = std::move(second)](auto values) mutable {
                if (values.at(0) == "b") {
                    signal.set_value();
                }
                return values.at(0) == "a";
            },
        };
        std::string written;
        b->operation = Sink{
            [&written](auto values) {
                written += values.at(0);
                return true;
            },
        };

        GraphParallelState parallel_state{graph, state, 3};
        check_tick(advance_graph(graph, state, parallel_state, {b}).at(0), 0, true);
        check_tick(advance_graph(graph, state, parallel_state, {b}).at(0), 1, true);
        const auto mixed = advance_graph(graph, state, parallel_state, {b, a});
        CHECK(std::holds_alternative<Exhausted>(mixed.at(0)));
        check_tick(mixed.at(1), 0, true);
        check_tick(advance_graph(graph, state, parallel_state, {a}).at(0), 1, false);
        CHECK(written == "ab");
        CHECK(reads == 3);
        CHECK(state.next_tick == 2);
        CHECK(parallel_state.in_flight.empty());
    }

    SECTION("a failed tick releases workers waiting at the output") {
        graph.vertices[0]->has_ordering = true;
        a->has_ordering = true;
        graph.vertices[1]->operation = TestTransform{
            [](auto values) {
                if (values.at(0) == "a") {
                    throw std::runtime_error("transform failed");
                }
                return values.at(0);
            },
        };
        GraphParallelState parallel_state{graph, state, 2};
        CHECK_THROWS_MATCHES(advance_graph(graph, state, parallel_state, {a}), std::runtime_error,
                             Catch::Matchers::Message("transform failed"));
        CHECK(parallel_state.in_flight.empty());
        CHECK(std::get<Sink>(a->operation).state.empty());
        CHECK(state.next_tick == 0);
    }
}

TEST_CASE("construct rejects a null source", "[graph][invalid]") {
    auto vertices = make_vertices("A");
    const std::vector<TestEdge> edges{{nullptr, vertices[0].get()}};
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
}

TEST_CASE("construct rejects a null destination", "[graph][invalid]") {
    auto vertices = make_vertices("A");
    const std::vector<TestEdge> edges{{vertices[0].get(), nullptr}};
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
}

TEST_CASE("construct rejects two null endpoints", "[graph][invalid]") {
    CHECK_THROWS_AS(construct(make_vertices("A"), {{nullptr, nullptr}}), std::invalid_argument);
}

TEST_CASE("construct rejects a source outside the graph", "[graph][invalid]") {
    auto vertices = make_vertices("A");
    TestVertex external{"A", TestTransform{}};
    const std::vector<TestEdge> edges{{&external, vertices[0].get()}};
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
    CHECK(external.children.empty());
}

TEST_CASE("construct rejects a destination outside the graph", "[graph][invalid]") {
    auto vertices = make_vertices("A");
    TestVertex external{"A", TestTransform{}};
    const std::vector<TestEdge> edges{{vertices[0].get(), &external}};
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
    CHECK(external.parents.empty());
}

TEST_CASE("construct rejects two endpoints outside the graph", "[graph][invalid]") {
    TestVertex from{"B", TestTransform{}};
    TestVertex to{"C", TestTransform{}};
    CHECK_THROWS_AS(construct(make_vertices("A"), {{&from, &to}}), std::invalid_argument);
    CHECK(from.children.empty());
    CHECK(to.parents.empty());
}

TEST_CASE("construct rejects edges with an empty vertex collection", "[graph][invalid]") {
    TestVertex from{"A", TestTransform{}};
    TestVertex to{"B", TestTransform{}};
    CHECK_THROWS_AS(construct(Vertices{}, {{&from, &to}}), std::invalid_argument);
    CHECK(from.children.empty());
    CHECK(to.parents.empty());
}

TEST_CASE("construct rejects an invalid edge after valid edges without modifying external vertices",
          "[graph][invalid]") {
    auto vertices = make_vertices("ABC");
    auto edges = make_edges(vertices, {{0, 1}, {1, 2}});
    TestVertex external{"D", TestTransform{}};
    edges.push_back({vertices[2].get(), &external});
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
    CHECK(external.parents.empty());
    CHECK(external.children.empty());
}

TEST_CASE("construct rejects duplicate edges", "[graph][invalid]") {
    auto vertices = make_vertices("AB");
    const auto edges = make_edges(vertices, {{0, 1}, {0, 1}});
    CHECK_THROWS_AS(construct(std::move(vertices), edges), std::invalid_argument);
}

TEST_CASE("construct distinguishes vertices with identical names", "[graph]") {
    auto vertices = make_vertices("AA");
    const auto original = vertex_pointers(vertices);
    const auto edges = make_edges(vertices, {{1, 0}});

    const auto graph = construct(std::move(vertices), edges);

    check_graph(graph, original, edges);
}

TEST_CASE("construct rejects vertices with pre-existing connections", "[graph][invalid]") {
    auto vertices = make_vertices("AB");
    auto* a = vertices[0].get();
    auto* b = vertices[1].get();
    SECTION("existing parent") { b->parents.push_back(a); }
    SECTION("existing child") { a->children.push_back(b); }
    SECTION("existing edge") {
        a->children.push_back(b);
        b->parents.push_back(a);
    }
    CHECK_THROWS_AS(construct(std::move(vertices), {}), std::invalid_argument);
}
