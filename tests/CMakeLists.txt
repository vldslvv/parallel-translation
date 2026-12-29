add_test(NAME install_uninstall COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_install.sh" "${PROJECT_BINARY_DIR}"
         WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

add_test(
    NAME help_flag_exits_successfully
    COMMAND parallel-translation --help
)
set_tests_properties(help_flag_exits_successfully PROPERTIES
    PASS_REGULAR_EXPRESSION "Usage:"
)

include(Catch)
add_compile_definitions(ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")

# Mirror src/ under tests/. Graph tests keep their own lightweight executable.
file(GLOB_RECURSE GRAPH_TESTS CONFIGURE_DEPENDS "graph/test_*.cpp")
file(GLOB_RECURSE INTEGRATION_TESTS CONFIGURE_DEPENDS "test_*.cpp")
list(REMOVE_ITEM INTEGRATION_TESTS ${GRAPH_TESTS})

add_executable(test_graph
    ${GRAPH_TESTS}
    ../src/graph/text_translation/graph.cpp
    ../src/readers/sentence_splitter.cpp
)
target_include_directories(test_graph PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_graph PRIVATE Catch2::Catch2WithMain)
catch_discover_tests(test_graph)

add_executable(test_integration ${INTEGRATION_TESTS})
target_include_directories(test_integration PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_integration PRIVATE translation_core Catch2::Catch2WithMain)
catch_discover_tests(test_integration)
