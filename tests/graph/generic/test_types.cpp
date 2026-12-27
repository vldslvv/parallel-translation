#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "graph/generic/types.hpp"

TEST_CASE("a vertex owns its supplied name", "[graph][vertex]") {
    std::string name = "Translate text";
    const Vertex<std::string_view, std::string, bool> vertex{name,
                                                             TransformOperation<std::string>{}};
    name = "Write output";
    CHECK(vertex.name == "Translate text");
}
