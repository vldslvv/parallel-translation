cmake_minimum_required(VERSION 3.30)

project(parallel-translation
    VERSION 0.1.0
    LANGUAGES CXX
)

# Conan sets both to "bin", which puts Morpheus under the executable's path.
# Let GNUInstallDirs use the configured cache values or its own defaults.
unset(CMAKE_INSTALL_BINDIR)
unset(CMAKE_INSTALL_LIBEXECDIR)
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(CLI11 REQUIRED)
find_package(Catch2 REQUIRED)
find_package(httplib REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(tomlplusplus REQUIRED)
find_package(spdlog REQUIRED)
find_package(PDFHummus REQUIRED)
find_package(poppler REQUIRED)
find_package(morpheus REQUIRED)

string(TOUPPER "${CMAKE_BUILD_TYPE}" PT_BUILD_TYPE_UPPER)
set(PT_MORPHEUS_PACKAGE_DIR "${morpheus_PACKAGE_FOLDER_${PT_BUILD_TYPE_UPPER}}")
if(NOT PT_MORPHEUS_PACKAGE_DIR)
    message(FATAL_ERROR "Cannot resolve Morpheus package directory from Conan metadata")
endif()

add_library(translation_core OBJECT
    src/app.cpp
    src/graph/text_translation/graph.cpp
    src/config.cpp
    src/common/process.cpp
    src/translators/stub.cpp
    src/translators/pass.cpp
    src/translators/morpheus.cpp
    src/translators/chat_api.cpp
    src/text/text.cpp
    src/readers/sentence_splitter.cpp
    src/readers/txt.cpp
    src/readers/pdf.cpp
    src/writers/txt.cpp
    src/writers/pdf.cpp
    src/formatters/plain.cpp
)

add_executable(parallel-translation src/main.cpp)
target_link_libraries(parallel-translation PRIVATE translation_core)

set(PT_MORPHEUS_INSTALL_LIBEXEC_DIR
    "${CMAKE_INSTALL_LIBEXECDIR}/parallel-translation/morpheus")
set(PT_MORPHEUS_INSTALL_SHARE_DIR
    "${CMAKE_INSTALL_DATADIR}/parallel-translation/morpheus")

install(TARGETS parallel-translation RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(PROGRAMS "${PT_MORPHEUS_PACKAGE_DIR}/bin/cruncher"
        DESTINATION "${PT_MORPHEUS_INSTALL_LIBEXEC_DIR}/bin")
install(DIRECTORY "${PT_MORPHEUS_PACKAGE_DIR}/libexec/morpheus"
        DESTINATION "${PT_MORPHEUS_INSTALL_LIBEXEC_DIR}/libexec"
        USE_SOURCE_PERMISSIONS)
install(DIRECTORY "${PT_MORPHEUS_PACKAGE_DIR}/res/stemlib"
        DESTINATION "${PT_MORPHEUS_INSTALL_SHARE_DIR}")

# Conan's Freetype target omits its headers, but the toolchain sets CMAKE_INCLUDE_PATH.
find_path(FREETYPE_INCLUDE_DIR NAMES ft2build.h REQUIRED)
target_include_directories(translation_core PUBLIC src "${FREETYPE_INCLUDE_DIR}")
target_link_libraries(translation_core PUBLIC
    CLI11::CLI11 httplib::httplib nlohmann_json::nlohmann_json
    tomlplusplus::tomlplusplus spdlog::spdlog PDFHummus::PDFWriter
    Freetype::Freetype poppler::poppler
)

foreach(target IN ITEMS translation_core parallel-translation)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()
# Map the symlinked home directory to the debugger's source path.
target_compile_options(translation_core PUBLIC
    $<$<CONFIG:Debug>:-fdebug-prefix-map=/home/vv=/mnt/shared_linux/home_shared>
)
target_compile_definitions(translation_core PRIVATE
    PT_MORPHEUS_PACKAGE_DIR="${PT_MORPHEUS_PACKAGE_DIR}"
    PT_INSTALL_BINDIR="${CMAKE_INSTALL_BINDIR}"
    PT_MORPHEUS_INSTALL_LIBEXEC_DIR="${PT_MORPHEUS_INSTALL_LIBEXEC_DIR}"
    PT_MORPHEUS_INSTALL_SHARE_DIR="${PT_MORPHEUS_INSTALL_SHARE_DIR}"
)

enable_testing()
add_subdirectory(tests)
