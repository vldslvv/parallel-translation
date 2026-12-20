#include <graph/types.hpp>
#include <memory>
#include <vector>

Graph construct(std::vector<std::unique_ptr<Vertex>> vertices,
                const std::vector<Edge>& connections);
