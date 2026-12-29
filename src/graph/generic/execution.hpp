#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <future>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "graph/generic/types.hpp"

struct GraphState {
    Counter next_tick = 0;
};

enum class TickStatus : std::uint8_t {
    Completed,
    Exhausted,
};

// Indicates that requested vertex can not yield any results
struct Exhausted {};

template <typename Output>
using GraphPull = std::variant<Tick<Output>, Exhausted>;

// Parallel execution types

template <typename Input, typename Data, typename Output>
struct GraphParallelState {
    using Vertex = ::Vertex<Input, Data, Output>;

    GraphParallelState(const Graph<Input, Data, Output>& graph,
                       const GraphState& state,
                       std::size_t parallelism)
        : parallelism(parallelism) {
        if (parallelism == 0) {
            throw std::invalid_argument("Parallelism must be positive");
        }

        // Preassign the tick gates for each vertex with ordering
        // Those vertices will execute their logic when its their turn to act
        for (const auto& v : graph.vertices) {
            if (v->has_ordering) {
                gates[v.get()] = state.next_tick;
            }
        }
    }

    const std::size_t parallelism;

    std::mutex mutex;
    std::condition_variable cv;
    Counter exhausted_at = std::numeric_limits<Counter>::max();
    std::unordered_map<Vertex*, Counter> gates;
    std::deque<std::future<TickStatus>> in_flight;
};

namespace graph_detail {

// Encapsulate function selection when visiting a vertex variant
// Essentially switch to proper function overload when visiting input, transform and output operations
template <typename... Functions>
struct VisitFunctions : Functions... {
    using Functions::operator()...;
};

// Gets the input values from parents for a requested vertex
// This function also cleans the cache from vertices' outputs that are no longer needed
template <typename Input, typename Data, typename Output>
std::vector<Data>
get_vertex_inputs(const OrderedVertex<Input, Data, Output>& ov,
                  std::unordered_map<Vertex<Input, Data, Output>*, Data>& intermediate_outputs) {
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

// Parallel execution
template <typename Input, typename Data, typename Output>
bool wait_for_turn(GraphParallelState<Input, Data, Output>& parallel_state,
                   Vertex<Input, Data, Output>* vertex,
                   Counter tick_id) {
    std::unique_lock lock(parallel_state.mutex);
    if (vertex->has_ordering) {
        const auto& next_tick = parallel_state.gates.at(vertex);
        // Wait until it's turn or the graph exhausted
        parallel_state.cv.wait(lock, [&next_tick, &parallel_state, tick_id] {
            return next_tick == tick_id || tick_id >= parallel_state.exhausted_at;
        });
    }
    return tick_id < parallel_state.exhausted_at;
}

template <typename Input, typename Data, typename Output>
void finish_turn(GraphParallelState<Input, Data, Output>& parallel_state,
                 Vertex<Input, Data, Output>* vertex,
                 Counter tick_id,
                 TickStatus result) {
    if (!vertex->has_ordering && result == TickStatus::Completed) {
        return;
    }
    {
        std::lock_guard lock(parallel_state.mutex);
        if (result == TickStatus::Exhausted) {
            parallel_state.exhausted_at = std::min(parallel_state.exhausted_at, tick_id);
        } else {
            ++parallel_state.gates.at(vertex);
        }
    }
    parallel_state.cv.notify_all();
}

// Side effects on the stateful vertices, such as input and output vertices
// goes through the topological order, and writes the results into map that serves as a cache
// cache is cleared when not needed
// This is an isolated unit of work in parallel execution
template <typename Input, typename Data, typename Output>
TickStatus execute_tick(Graph<Input, Data, Output>& graph,
                        GraphParallelState<Input, Data, Output>& parallel_state,
                        Counter tick_id) {
    using Vertex = ::Vertex<Input, Data, Output>;
    using OrderedVertex = ::OrderedVertex<Input, Data, Output>;
    // We can only have Data in intermediate outputs
    std::unordered_map<Vertex*, Data> intermediate_outputs{};

    for (const OrderedVertex& ov : graph.topological_order) {
        // Wait if ordering is required
        if (!wait_for_turn(parallel_state, ov.vertex, tick_id)) {
            return TickStatus::Exhausted;
        }

        // TODO: does this need to be static or it already is?
        auto vertex_ops = VisitFunctions{
            [&](InputOperation<Input, Data>& op) -> TickStatus {
                if (ov.vertex->has_ordering && op.exhausted) {
                    return TickStatus::Exhausted;
                }

                auto data = op.function(op.input);
                if (!data.has_value()) {
                    if (ov.vertex->has_ordering) {
                        op.exhausted = true;
                    }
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
                    .id = tick_id,
                    .data = std::move(output),
                };
                std::lock_guard lock(parallel_state.mutex);
                if (op.state.empty() || op.state.back().id < tick_id) {
                    op.state.push_back(std::move(tick));
                } else {
                    // Unordered outputs can finish out of tick order
                    auto pos = std::ranges::lower_bound(op.state, tick_id, {}, &Tick<Output>::id);
                    op.state.insert(pos, std::move(tick));
                }

                return TickStatus::Completed;
            },
        };

        TickStatus result = TickStatus::Exhausted;
        try {
            result = ov.vertex->operation.visit(vertex_ops);
        } catch (...) {
            // Let earlier ticks finish and unblock the ones waiting for this tick
            finish_turn(parallel_state, ov.vertex, tick_id, TickStatus::Exhausted);
            throw;
        }

        finish_turn(parallel_state, ov.vertex, tick_id, result);
        if (result == TickStatus::Exhausted) {
            return result;
        }
    }

    return TickStatus::Completed;
};

template <typename Input, typename Data, typename Output>
TickStatus collect_next_tick(Graph<Input, Data, Output>& graph,
                             GraphState& state,
                             GraphParallelState<Input, Data, Output>& parallel_state) {
    auto& in_flight = parallel_state.in_flight;

    // Schedule up to parallelism ticks, collect them in tick order
    const auto policy =
        parallel_state.parallelism == 1 ? std::launch::deferred : std::launch::async;
    while (in_flight.size() < parallel_state.parallelism) {
        const auto next = state.next_tick + in_flight.size();
        {
            std::lock_guard lock(parallel_state.mutex);
            // Stop scheduling new ticks on exhaustion, proceed to collection of running ticks
            if (next >= parallel_state.exhausted_at) {
                break;
            }
        }
        const auto tick_id = static_cast<Counter>(next);
        in_flight.push_back(std::async(policy, [&graph, &parallel_state, tick_id] {
            return execute_tick(graph, parallel_state, tick_id);
        }));
    }

    if (!in_flight.empty()) {
        // Wait for the oldest tick even if later ticks have already finished
        auto tick = std::move(in_flight.front());
        in_flight.pop_front();
        try {
            if (tick.get() == TickStatus::Completed) {
                // Make this tick's cached outputs available to advance_graph
                ++state.next_tick;
                return TickStatus::Completed;
            }
        } catch (...) {
            // Wait for the remaining ticks before propagating the worker's exception
            in_flight.clear();
            throw;
        }
    }

    // Discard later results. Clearing the futures waits for running ticks to finish.
    in_flight.clear();
    return TickStatus::Exhausted;
}

} // namespace graph_detail

// This function should run though the whole graph and return output from requested vertex or vertices
template <typename Input, typename Data, typename Output>
std::vector<GraphPull<Output>>
advance_graph(Graph<Input, Data, Output>& graph,
              GraphState& state,
              GraphParallelState<Input, Data, Output>& parallel_state,
              const std::vector<Vertex<Input, Data, Output>*>& outputs) {
    using Vertex = ::Vertex<Input, Data, Output>;

    std::vector<GraphPull<Output>> results;
    results.reserve(outputs.size());
    bool exhausted = false;

    for (Vertex* v_out : outputs) {
        // If output is exhausted, keep bool exhausted unchanged, otherwise set it to false
        // If output vertex has cached output, return from it
        // Otherwise, execute graph tick and then query from output vertex cache again
        // If the queue is still empty, return exhausted

        auto& op = std::get<OutputOperation<Data, Output>>(v_out->operation);
        auto& cache = op.state;

        std::unique_lock lock(parallel_state.mutex);
        // Only expose cached outputs from ticks already collected
        auto ready = [&cache, &state] {
            return !cache.empty() && cache.front().id < state.next_tick;
        };
        if (!ready() && !exhausted) {
            lock.unlock();
            exhausted = graph_detail::collect_next_tick(graph, state, parallel_state) ==
                        TickStatus::Exhausted;
            lock.lock();
        }

        if (!ready()) {
            results.emplace_back(Exhausted{});
            continue;
        }

        results.emplace_back(std::move(cache.front()));
        cache.pop_front();
    }

    return results;
}
