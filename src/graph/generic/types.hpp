#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

template <typename Out, typename... Args>
using VertexFnTemplate = std::move_only_function<Out(Args...)>;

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
using Operation = std::
    variant<InputOperation<Input, Data>, TransformOperation<Data>, OutputOperation<Data, Output>>;

template <typename Input, typename Data, typename Output>
struct Vertex {
    explicit Vertex(std::string vertex_name, Operation<Input, Data, Output> value)
        : name(std::move(vertex_name)), operation(std::move(value)) {}

    std::string name;
    Operation<Input, Data, Output> operation;
    bool has_ordering = false;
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
};
