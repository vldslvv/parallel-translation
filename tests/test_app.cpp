#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <iterator>

#include "app.hpp"
#include "common/exit_codes.hpp"
#include "test_helpers.hpp"

using test_assets::input;
using test_assets::output;

TEST_CASE("translates input file to output file", "[integration]") {
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "stub",
        "--postprocessor-provider", "none",
        "--reader-path", input,
        "--writer-path", output,
    };
    // clang-format on

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);

    auto out = read_file(output);
    CHECK(!out.empty());
    // stub replaces every word with "Stub", separators are preserved
    CHECK(out.starts_with("Cogito, ergo sum.\nStub, Stub Stub.\n\n"));

    std::remove(output);
}

TEST_CASE("errors on non-existent input file", "[integration]") {
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "stub",
        "--postprocessor-provider", "none",
        "--reader-path", ASSETS_DIR "/nonexistent.txt", // NOLINT(bugprone-suspicious-missing-comma)
        "--writer-path", output,
    };
    // clang-format on

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == exit_code::input_error);
}

TEST_CASE("translation graph accepts a parallelism override", "[integration]") {
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "stub",
        "--postprocessor-provider", "none",
        "--reader-path", input,
        "--writer-path", output,
        "--backend-parallelism", "2",
    };
    // clang-format on

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == exit_code::success);
    CHECK(read_file(output).starts_with("Cogito, ergo sum.\nStub, Stub Stub.\n\n"));

    std::remove(output);
}
