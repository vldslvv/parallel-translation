#include "readers/reader.hpp"
#include "readers/sentence_splitter.hpp"
#include "writers/pdf.hpp"
#include "writers/writer.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>

TEST_CASE("pdf writer creates a file", "[pdf]") {
    const std::string out = std::string(ASSETS_DIR) + "/test_output.pdf";
    {
        PdfWriter pw(out);
        REQUIRE(pw.is_open());
        CHECK(pw.write_pair("Hello world.", "Hola mundo.") == 0);
    }
    REQUIRE(std::filesystem::exists(out));
    REQUIRE(std::filesystem::file_size(out) > 0);
    std::remove(out.c_str());
}

TEST_CASE("pdf sink writes a pair", "[pdf]") {
    const std::string out = std::string(ASSETS_DIR) + "/test_formatted.pdf";
    {
        auto sink = pdf_writer(out);
        REQUIRE(sink.has_value());
        auto result = sink->function({"Original sentence.", "Translated sentence."});
        CHECK(std::get<int>(result) == 0);
    }
    REQUIRE(std::filesystem::exists(out));
    auto reader = pdf_reader(out);
    CHECK(read_sentence(reader) == "Original sentence.");
    CHECK(read_sentence(reader) == "Translated sentence.");
    CHECK(read_sentence(reader) == std::nullopt);
    std::remove(out.c_str());
}
