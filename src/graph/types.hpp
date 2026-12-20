#pragma once
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include <bit>
#include <cstddef>


template <typename Out, typename... Args> using VertexFnTemplate = std::function<Out(Args...)>;

// List possible functions
// TODO: probably have to pass ticks, not just strings
using TransformFn = VertexFnTemplate<std::string, std::string>;
using FileReaderFn = VertexFnTemplate<std::string, std::filesystem::path>;
using SinkFn = VertexFnTemplate<bool, std::string>;

using Counter = std::uint32_t;

template <typename Data> struct Tick {
    Counter id;
    Data data;
};

// Behaviour introduces a type level control of statelessness
template <typename Function, typename State = void> struct BehaviourTemplate {
    Function function;
    State state;
};

template <typename Function> struct BehaviourTemplate<Function, void> {
    Function function;
};

using TickState = std::deque<Tick<std::string>>;
using FileInputBehaviour = BehaviourTemplate<FileReaderFn, TickState>;
using FileOutputBehaviour = BehaviourTemplate<SinkFn, TickState>;
using TransformBehaviour = BehaviourTemplate<TransformFn>;

using Behaviour = std::variant<FileInputBehaviour, FileOutputBehaviour, TransformBehaviour>;

struct Vertex {
    explicit Vertex(std::string vertex_name, Behaviour value)
        : name(std::move(vertex_name)), behaviour(std::move(value)) {}

    std::string name;
    Behaviour behaviour;
    std::vector<Vertex*> children;
    std::vector<Vertex*> parents;
};

struct Edge {
    Vertex* from;
    Vertex* to;

    bool operator==(const Edge&) const = default;
};

template <>
struct std::hash<Edge> {
    std::size_t operator()(const Edge& edge) const noexcept {
        auto hash = std::hash<Vertex*>{};
        // Distinguishes from/to and to/from edges
        return hash(edge.from) ^ std::rotl(hash(edge.to), 1);
    }
};

struct Graph {
    std::vector<std::unique_ptr<Vertex>> vertices;
    std::vector<Vertex*> topological_order;
};

// TODO make executor engine
