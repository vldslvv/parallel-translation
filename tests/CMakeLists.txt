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

add_executable(test_integration
    ${INTEGRATION_TESTS}
    ../src/app.cpp
    ../src/graph/text_translation/graph.cpp
    ../src/common/process.cpp
    ../src/text/text.cpp
    ../src/config.cpp
    ../src/translators/stub.cpp
    ../src/translators/pass.cpp
    ../src/translators/morpheus.cpp
    ../src/translators/chat_api.cpp
    ../src/readers/sentence_splitter.cpp
    ../src/readers/txt.cpp
    ../src/readers/pdf.cpp
    ../src/writers/txt.cpp
    ../src/writers/pdf.cpp
    ../src/formatters/plain.cpp
)
# FREETYPE_INCLUDE_DIR is resolved in the root CMakeLists via find_path.
# See that file for the full explanation of why the include path must be set
# explicitly rather than relying on the Freetype::Freetype target.
target_include_directories(test_integration PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}
    "${FREETYPE_INCLUDE_DIR}"
)
target_link_libraries(test_integration PRIVATE
    Catch2::Catch2WithMain
    CLI11::CLI11
    httplib::httplib
    nlohmann_json::nlohmann_json
    tomlplusplus::tomlplusplus
    spdlog::spdlog
    poppler::poppler
    PDFHummus::PDFWriter
    Freetype::Freetype
)
target_compile_options(test_integration PRIVATE
    # /home/vv is a symlink to /mnt/shared_linux/home_shared, causing the compiler
    # to embed symlink paths in debug info that the debugger can't resolve.
    # This rewrites them to the real path at compile time.
    $<$<CONFIG:Debug>:-fdebug-prefix-map=/home/vv=/mnt/shared_linux/home_shared>
)
target_compile_definitions(test_integration PRIVATE
    PT_MORPHEUS_PACKAGE_DIR="${PT_MORPHEUS_PACKAGE_DIR}"
    PT_INSTALL_BINDIR="${CMAKE_INSTALL_BINDIR}"
    PT_MORPHEUS_INSTALL_LIBEXEC_DIR="${PT_MORPHEUS_INSTALL_LIBEXEC_DIR}"
    PT_MORPHEUS_INSTALL_SHARE_DIR="${PT_MORPHEUS_INSTALL_SHARE_DIR}"
)
catch_discover_tests(test_integration)
