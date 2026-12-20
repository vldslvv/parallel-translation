#pragma once

#include <fstream>
#include <string>

namespace test_assets {
inline constexpr const char* input = ASSETS_DIR "/latin_example.txt";
inline constexpr const char* output = ASSETS_DIR "/latin_example_out.txt";
} // namespace test_assets

inline std::string read_file(const char* path) {
    std::ifstream f{path};
    return {std::istreambuf_iterator<char>{f}, {}};
}
