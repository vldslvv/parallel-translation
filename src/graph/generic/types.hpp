#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

template <typename Out, typename... Args>
using VertexFnTemplate = std::function<Out(Args...)>;

// List possible functions
template <typename Data>
using TransformFn = VertexFnTemplate<Data, Data>;
template <typename Input, typename Data>
using FileReaderFn = VertexFnTemplate<Data, Input>;
template <typename Data, typename Output>
using SinkFn = VertexFnTemplate<Output, Data>;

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
    TickState<Data> state;
};

template <typename Data>
struct TransformOperation {
    TransformFn<Data> function;
};

template <typename Data, typename Output>
struct OutputOperation {
    SinkFn<Data, Output> function;
    TickState<Data> state;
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
struct Graph {
    std::vector<std::unique_ptr<Vertex<Input, Data, Output>>> vertices;
    std::vector<Vertex<Input, Data, Output>*> topological_order;
    Counter next_tick = 0;
    bool exhausted = false;
};

// This function should run though the whole graph and return output from requested vertex or vertices
template <typename Input, typename Data, typename Output>
std::vector<Tick<Data>> advance_graph(Graph<Input, Data, Output>& graph,
                                      const std::vector<Vertex<Input, Data, Output>*>& outputs) {

};
