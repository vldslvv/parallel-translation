#include "graph/order.hpp"
#include "graph/types.hpp"
#include <cstddef>
#include <expected>
#include <format>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

std::vector<Vertex*> find_cycle(const Graph& graph, const std::vector<Vertex*>& order,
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
    stack.reserve(graph.vertices.size() - order.size());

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

} // namespace

std::expected<std::vector<Vertex*>, std::string> topological_sort(const Graph& graph) {
    auto order = std::vector<Vertex*>{};
    order.reserve(graph.vertices.size());

    std::queue<Vertex*> ready;
    std::unordered_map<Vertex*, std::size_t> in_degree;

    // Pass though vertices, recording unprocessed parents size
    for (const auto& v : graph.vertices) {
        if (v->parents.empty()) {
            ready.push(v.get());
        }

        in_degree[v.get()] = v->parents.size();
    }

    // For each vertex ready to be processed, go through children
    // decrement in_degree and queue them if degree is zero
    while (!ready.empty()) {
        auto* v = ready.front();
        ready.pop();

        // Add to order
        order.push_back(v);

        // Process each child
        for (auto* c : v->children) {
            if (--in_degree.at(c) == 0) {
                ready.push(c);
            }
        }
    }

    // If we processed all vertices, we can consider a sorting completed
    if (order.size() == graph.vertices.size()) {
        return order;
    }

    // If we are here, there's a cycle
    return std::unexpected(format_cycle(find_cycle(graph, order, in_degree)));
};
