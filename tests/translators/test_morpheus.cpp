#include <catch2/catch_test_macros.hpp>

#include "translators/morpheus.hpp"

TEST_CASE("morpheus postprocessor handles repeated calls through one translator", "[translator]") {
    auto translate = make_morpheus_macron_translator();

    CHECK(translate.function({"firmamenti."}) == "firmāmentī.");
    CHECK(translate.function({"caelum."}) == "caelum.");
    CHECK(translate.function({"?!"}) == "?!");
}

TEST_CASE("morpheus postprocessor preserves unrecognized words mixed with latin", "[translator]") {
    auto translate = make_morpheus_macron_translator();

    CHECK(translate.function({"firmamenti zzzznotlatin."}) == "firmāmentī zzzznotlatin.");
}
