#include <graph/order.hpp>
#include <graph/types.hpp>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

void connect(const Edge& edge) {
    edge.from->children.push_back(edge.to);
    edge.to->parents.push_back(edge.from);
};

} // namespace

Graph construct(std::vector<std::unique_ptr<Vertex>> vertices,
                const std::vector<Edge>& connections) {
    // TODO: validate maybe -- connections should only connect the vertices
    for (const auto edge : connections) {
        connect(edge);
    }
    auto order = topological_sort(vertices);
    if (!order.has_value()) {
        throw std::logic_error(order.error());
    }

    return Graph{
        .vertices = std::move(vertices),
        .topological_order = std::move(*order),
    };
};
