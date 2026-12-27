#pragma once

#include "graph/generic/types.hpp"
#include <cstddef>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace graph_detail {

template <typename Vertex>
std::vector<Vertex*> find_cycle(std::size_t remaining,
                                std::unordered_map<Vertex*, std::size_t>& in_degree) {
    // Search for the first unprocessed vertex
    Vertex* vertex_in_loop{};
    for (const auto& [vertex, degree] : in_degree) {
        if (degree > 0) {
            vertex_in_loop = vertex;
            break;
        }
    }

    // Go through unprocessed vertices and exit on first visited vertex, detecting a cycle.
    auto stack = std::vector<Vertex*>{vertex_in_loop};
    // Reserve what remains unallocated in the order vector
    stack.reserve(remaining);

    auto visited = std::unordered_set<Vertex*>();
    auto loop_in_order = std::vector<Vertex*>{};

    while (!stack.empty()) {
        auto* vertex = stack.back();
        stack.pop_back();

        // Add to cycle print since we want to show tha actual loop even if one elemen is added
        // twice
        loop_in_order.push_back(vertex);

        if (!visited.contains(vertex)) {
            visited.insert(vertex);
        } else {
            break;
        }

        // Go through only through the vertices that have degree > 0
        // progress through parents as they are guaranteed to have unprocessed vertices
        // while children might not be a part of the cycle we're looking for
        for (auto* const p : vertex->parents) {
            if (in_degree[p] > 0) {
                stack.push_back(p);
            }
        }
    }

    return loop_in_order;
}

template <typename Vertex>
std::string format_cycle(const std::vector<Vertex*>& loop_in_order) {
    // Create a string representation of a loop
    // Draw arrows backwards since we iterate through parents, i.e. reverse order
    std::string loop_details = "Loop found: ";
    for (std::size_t i = 0; i < loop_in_order.size(); ++i) {
        if (i > 0) {
            loop_details += " <- ";
        }
        loop_details += std::format("Vertex {}", loop_in_order[i]->name);
    }
    return loop_details;
}

} // namespace graph_detail

template <typename Input, typename Data, typename Output>
std::expected<std::vector<OrderedVertex<Input, Data, Output>>, std::string>
topological_sort(const std::vector<std::unique_ptr<Vertex<Input, Data, Output>>>& vertices) {
    using OrderedVertex = ::OrderedVertex<Input, Data, Output>;
    using Vertex = ::Vertex<Input, Data, Output>;

    auto order = std::vector<OrderedVertex>{};
    order.reserve(vertices.size());

    std::queue<Vertex*> ready;
    // How many parents unvisited each vertex has
    std::unordered_map<Vertex*, std::size_t> in_degree{};
    // How many unvisited children each parent has
    std::unordered_map<Vertex*, std::size_t> remaining_children{};

    // Pass though vertices, recording unprocessed parents and children size
    for (const auto& v : vertices) {
        if (v->parents.empty()) {
            ready.push(v.get());
        }

        in_degree[v.get()] = v->parents.size();
        remaining_children[v.get()] = v->children.size();
    }

    // For each vertex ready to be processed, go through children
    // decrement in_degree and queue them if degree is zero
    // For each parent
    while (!ready.empty()) {
        auto* v = ready.front();
        ready.pop();

        // Process each child
        for (auto* c : v->children) {
            if (--in_degree.at(c) == 0) {
                ready.push(c);
            }
        }

        OrderedVertex ov{.vertex = v, .release_parents = {}};

        // Record remaining children and once no children left, record at last child to release
        for (auto* p : v->parents) {
            if (--remaining_children.at(p) == 0) {
                ov.release_parents.push_back(p);
            }
        }

        // Add to order
        order.push_back(std::move(ov));
    }

    // If we processed all vertices, we can consider a sorting completed
    if (order.size() == vertices.size()) {
        return order;
    }

    // If we are here, there's a cycle
    return std::unexpected(graph_detail::format_cycle(
        graph_detail::find_cycle(vertices.size() - order.size(), in_degree)));
};
