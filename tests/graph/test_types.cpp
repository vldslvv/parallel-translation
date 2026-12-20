#include <catch2/catch_test_macros.hpp>

#include <string>

#include "graph/types.hpp"

TEST_CASE("a vertex owns its supplied name", "[graph][vertex]") {
    std::string name = "Translate text";
    const Vertex vertex{name, TransformBehaviour{}};
    name = "Write output";
    CHECK(vertex.name == "Translate text");
}
