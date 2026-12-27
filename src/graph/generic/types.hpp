#pragma once
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

template <typename Out, typename... Args>
using VertexFnTemplate = std::function<Out(Args...)>;

// List possible functions
// TODO: merge with Operation struct for readability
template <typename Data>
using TransformFn = VertexFnTemplate<Data, std::vector<Data>>;
template <typename Input, typename Data>
using FileReaderFn = VertexFnTemplate<std::optional<Data>, Input&>;
template <typename Data, typename Output>
using SinkFn = VertexFnTemplate<Output, std::vector<Data>>;

using Counter = std::uint32_t;

template <typename Data>
struct Tick {
    Counter id;
    Data data;
};

template <typename Data>
using TickState = std::deque<Tick<Data>>;

template <typename Input, typename Data>
struct InputOperation {
    FileReaderFn<Input, Data> function;
    Input input;
    bool exhausted = false;
};

template <typename Data>
struct TransformOperation {
    TransformFn<Data> function;
};

template <typename Data, typename Output>
struct OutputOperation {
    SinkFn<Data, Output> function;
    TickState<Output> state;
};

template <typename Input, typename Data, typename Output>
using Operation = std::variant<InputOperation<Input, Data>, TransformOperation<Data>,
                               OutputOperation<Data, Output>>;

template <typename Input, typename Data, typename Output>
struct Vertex {
    explicit Vertex(std::string vertex_name, Operation<Input, Data, Output> value)
        : name(std::move(vertex_name)), operation(std::move(value)) {}

    std::string name;
    Operation<Input, Data, Output> operation;
    std::vector<Vertex*> children;
    std::vector<Vertex*> parents;
};

template <typename Input, typename Data, typename Output>
struct Edge {
    Vertex<Input, Data, Output>* from;
    Vertex<Input, Data, Output>* to;

    bool operator==(const Edge&) const = default;
};

template <typename Input, typename Data, typename Output>
struct std::hash<Edge<Input, Data, Output>> {
    std::size_t operator()(const Edge<Input, Data, Output>& edge) const noexcept {
        auto hash = std::hash<Vertex<Input, Data, Output>*>{};
        // Distinguishes from/to and to/from edges
        return hash(edge.from) ^ std::rotl(hash(edge.to), 1);
    }
};

template <typename Input, typename Data, typename Output>
struct OrderedVertex {
    Vertex<Input, Data, Output>* vertex;
    // Tells what parents are not used after this vertex in topological order
    std::vector<Vertex<Input, Data, Output>*> release_parents;
};

template <typename Input, typename Data, typename Output>
struct Graph {
    std::vector<std::unique_ptr<Vertex<Input, Data, Output>>> vertices;
    std::vector<OrderedVertex<Input, Data, Output>> topological_order;
    Counter next_tick = 0;
};

// Indicates that requested vertex can not yield any results
struct Exhausted {};

template <typename Output>
using GraphPull = std::variant<Tick<Output>, Exhausted>;

namespace {

// Encapsulate function selection when visiting a vertex variant
// Essentially switch to proper function overload when visiting input, transform and output operations
template <typename... Functions>
struct VisitFunctions : Functions... {
    using Functions::operator()...;
};

enum class TickStatus : std::uint8_t {
    Completed,
    Exhausted,
};

// This function also cleans up the cache from values that are no longer needed
template <typename Input, typename Data, typename Output>
std::vector<Data> get_vertex_inputs(const OrderedVertex<Input, Data, Output>& ov, std::unordered_map<Vertex<Input, Data, Output>*, Data>& intermediate_outputs) {
        std::vector<Data> inputs{};
        inputs.reserve(ov.vertex->parents.size());

        for (auto* parent : ov.vertex->parents) {
            // Cleanup the intermediate data if this vertex has parents to release
            if (std::ranges::contains(ov.release_parents, parent)) {
                auto input = intermediate_outputs.extract(parent);
                inputs.push_back(std::move(input.mapped()));
            } else {
                const auto& input = intermediate_outputs.at(parent);
                inputs.push_back(input);
            }
        }

        return inputs;
}

// Side effects on the stateful vertices, such as input and output vertices
// goes through the topological order, and writes the results into map that serves as a cache
// cache is cleared when not needed
template <typename Input, typename Data, typename Output>
TickStatus execute_tick(Graph<Input, Data, Output>& graph) {
    using Vertex = ::Vertex<Input, Data, Output>;
    using OrderedVertex = ::OrderedVertex<Input, Data, Output>;
    // We can only have Data in intermediate outputs
    std::unordered_map<Vertex*, Data> intermediate_outputs{};

    for (const OrderedVertex& ov : graph.topological_order) {
        auto vertex_ops = VisitFunctions{
            [&](InputOperation<Input, Data>& op) -> TickStatus {
                if (op.exhausted) {
                    return TickStatus::Exhausted;
                }
                auto data = op.function(op.input);
                op.exhausted = !data.has_value();

                if (op.exhausted) {
                    return TickStatus::Exhausted;
                }

                intermediate_outputs.emplace(ov.vertex, std::move(*data));
                return TickStatus::Completed;
            },
            [&](TransformOperation<Data>& op) -> TickStatus {
                auto inputs = get_vertex_inputs(ov, intermediate_outputs);
                auto data = op.function(std::move(inputs));
                intermediate_outputs.emplace(ov.vertex, std::move(data));

                return TickStatus::Completed;
            },
            // Output doesn't return directly, but expects consumer to get the value from
            // cached outputs. This is done for consistent output retrieval and the fact
            // that we don't necessarily pull all the group outpus at once
            [&](OutputOperation<Data, Output>& op) -> TickStatus {
                auto inputs = get_vertex_inputs(ov, intermediate_outputs);
                auto output = op.function(std::move(inputs));
                auto tick = Tick<Output>{
                    .id = graph.next_tick,
                    .data = std::move(output),
                };
                op.state.push_back(std::move(tick));

                return TickStatus::Completed;
            },
        };

        auto result = ov.vertex->operation.visit(vertex_ops);
        if (result == TickStatus::Exhausted) {
            return result;
        }
    }

    ++graph.next_tick;
    return TickStatus::Completed;
};

}

// This function should run though the whole graph and return output from requested vertex or vertices
template <typename Input, typename Data, typename Output>
std::vector<GraphPull<Output>> advance_graph(Graph<Input, Data, Output>& graph,
                                      const std::vector<Vertex<Input, Data, Output>*>& outputs) {
    using Vertex = ::Vertex<Input, Data, Output>;

    std::vector<GraphPull<Output>> results;
    results.reserve(outputs.size());
    bool exhausted = false;

    for (Vertex *v_out : outputs) {
        // If output is exhausted, keep bool exhausted unchanged, otherwise set it to false
        // If output vertex has cached output, return from it
        // Otherwise, execute graph tick and then query from output vertex cache again
        // If the queue is still empty, return exhausted

        auto& op = std::get<OutputOperation<Data, Output>>(v_out->operation);
        auto& cache = op.state;

        if (cache.empty() && !exhausted) {
            exhausted = execute_tick(graph) == TickStatus::Exhausted;
        }

        if (cache.empty()) {
            results.emplace_back(Exhausted{});
            continue;
        }

        results.emplace_back(std::move(cache.front()));
        cache.pop_front();
    }

    return results;
}
