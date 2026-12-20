#include <graph/order.hpp>
#include <graph/types.hpp>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include <unordered_set>

namespace {

void connect(const Edge& edge) {
    edge.from->children.push_back(edge.to);
    edge.to->parents.push_back(edge.from);
};

std::optional<std::string> validate_graph(const std::vector<std::unique_ptr<Vertex>>& vertices, const std::vector<Edge>& edges) {
    // Validate if edges contain only listed vertices
    auto vertices_lookup = std::unordered_set<Vertex*>{};
    vertices_lookup.reserve(vertices.size());

    // Validate if edges are unique
    auto edges_lookup = std::unordered_set<std::pair<Vertex*, Vertex*>>{};

    for (const auto& v : vertices) {
        if (!v) {
            throw std::invalid_argument("Null vertex");
        }
        vertices_lookup.insert(v.get());
    }
    std::string error{};
    for (const auto& [from, to] : edges) {

        if (to == nullptr || from == nullptr) {
            error += std::format("Edge has null pointer");
            break;
        }

        if (!vertices_lookup.contains(from)) {
            if (!error.empty()) {
                error += "; ";
            }
            error += std::format("{} is not listed", from->name);

        }
        if (!vertices_lookup.contains(to)) {
            if (!error.empty()) {
                error += "; ";
            }
            error += std::format("{} is not listed", to->name);
        }
    }

    return error.empty() ? std::nullopt : std::optional(error);
}

} // namespace

Graph construct(std::vector<std::unique_ptr<Vertex>> vertices,
                const std::vector<Edge>& edges) {

    auto maybe_error = validate_graph(vertices, edges);
    if (maybe_error) {
        throw std::invalid_argument(*maybe_error);
    }

    // Construct the graph -- validation is deliberately performed pre-mutation
    for (const auto edge : edges) {
        connect(edge);
    }
    auto order = topological_sort(vertices);
    if (!order.has_value()) {
        throw std::invalid_argument(order.error());
    }

    return Graph{
        .vertices = std::move(vertices),
        .topological_order = std::move(*order),
    };
};
