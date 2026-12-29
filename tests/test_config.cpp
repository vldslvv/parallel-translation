#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "common/exit_codes.hpp"
#include "config.hpp"
#include "config_helpers.hpp"
#include "test_helpers.hpp"

using test_assets::input;
using test_assets::output;

namespace {

Config get_test_config() {
    const char* argv[] = {"app", "--reader-path", input, "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));
    REQUIRE(parsed.has_value());
    return std::move(parsed).value();
}

} // namespace

TEST_CASE("loads provider-specific chat api config from toml and env", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend]\n"
              "parallelism = 3\n"
              "\n"
              "[backend.chat_api]\n"
              "provider = \"openrouter\"\n"
              "\n"
              "[backend.chat_api.ollama]\n"
              "host = \"http://ollama.invalid\"\n"
              "model = \"llama3\"\n"
              "api_key = \"ollama-key\"\n"
              "\n"
              "[backend.chat_api.openrouter]\n"
              "host = \"https://openrouter.invalid\"\n"
              "model = \"anthropic/claude-sonnet-4\"\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", "openai/gpt-4o-mini"};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", "from-env"};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "openrouter");
    CHECK(chat.host == "https://openrouter.invalid");
    CHECK(chat.model == "openai/gpt-4o-mini");
    CHECK(chat.api_key == "from-env");
    CHECK(chat.api_style == "openai-chat-completions");
    CHECK(chat.endpoint_path == "/api/v1/chat/completions");
    CHECK(cfg.backend.parallelism == 3);
    CHECK(cfg.reader.path == input);
    CHECK(cfg.reader.format == "txt");
    CHECK(cfg.writer.path == output);
    CHECK(cfg.writer.format == "txt");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("chat provider env switches selected provider without changing provider tables",
          "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"ollama\"\n"
              "\n"
              "[backend.chat_api.ollama]\n"
              "host = \"http://ollama.invalid\"\n"
              "model = \"llama3\"\n"
              "\n"
              "[backend.chat_api.openrouter]\n"
              "host = \"https://openrouter.invalid\"\n"
              "model = \"google/gemma-4-31b-it\"\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", "openrouter"};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "openrouter");
    CHECK(chat.host == "https://openrouter.invalid");
    CHECK(chat.model == "google/gemma-4-31b-it");
    CHECK(chat.api_key == "from-file");
    CHECK(chat.api_style == "openai-chat-completions");
    CHECK(chat.endpoint_path == "/api/v1/chat/completions");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("defaults chat api host by provider", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"openrouter\"\n"
              "\n"
              "[backend.chat_api.openrouter]\n"
              "model = \"google/gemma-4-31b-it\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "openrouter");
    CHECK(chat.host == "https://openrouter.ai");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("opencode chat provider resolves config and defaults", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"opencode\"\n"
              "\n"
              "[backend.chat_api.opencode]\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "opencode");
    CHECK(chat.host == "https://opencode.ai");
    CHECK(chat.model == "kimi-k2.6");
    CHECK(chat.api_key == "from-file");
    CHECK(chat.api_style == "openai-chat-completions");
    CHECK(chat.endpoint_path == "/zen/go/v1/chat/completions");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("openrouter anthropic model resolves to anthropic messages", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"openrouter\"\n"
              "\n"
              "[backend.chat_api.openrouter]\n"
              "model = \"anthropic/claude-sonnet-4\"\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "openrouter");
    CHECK(chat.host == "https://openrouter.ai");
    CHECK(chat.model == "anthropic/claude-sonnet-4");
    CHECK(chat.api_key == "from-file");
    CHECK(chat.api_style == "anthropic-messages");
    CHECK(chat.endpoint_path == "/api/v1/messages");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("unsupported reader extension is rejected", "[config]") {
    auto config_dir = make_config_dir();
    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};

    const char* argv[] = {"app", "--reader-path", "input.epub", "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));

    CHECK(!parsed);
    CHECK(parsed.error() == exit_code::usage_error);

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("invalid toml config is rejected", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api\n"
              "provider = \"openrouter\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};

    const char* argv[] = {"app", "--reader-path", input, "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));

    CHECK(!parsed);
    CHECK(parsed.error() == exit_code::usage_error);

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("missing config home falls back to defaults", "[config]") {
    EnvVar xdg{"XDG_CONFIG_HOME", nullptr};
    EnvVar home{"HOME", nullptr};

    const char* argv[] = {"app", "--reader-path", input, "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));
    REQUIRE(parsed);

    CHECK(parsed->backend.chat_api.provider == "ollama");
    CHECK(parsed->backend.chat_api.host == "http://localhost:11434");
    CHECK(parsed->backend.parallelism == 4);
    CHECK(parsed->postprocessing.provider == "morpheus");
    CHECK(parsed->postprocessing.breves == false);
    CHECK(parsed->reader.path == input);
    CHECK(parsed->reader.format == "txt");
    CHECK(parsed->writer.path == output);
    CHECK(parsed->writer.format == "txt");
}

TEST_CASE("reader and writer paths from config resolve formats", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[reader]\n"
              "path = \"book.pdf\"\n"
              "\n"
              "[writer]\n"
              "path = \"parallel.pdf\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};

    const char* argv[] = {"app"};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));
    REQUIRE(parsed);

    CHECK(parsed->reader.path == "book.pdf");
    CHECK(parsed->reader.format == "pdf");
    CHECK(parsed->writer.path == "parallel.pdf");
    CHECK(parsed->writer.format == "pdf");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("ollama selected config preserves api key", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"ollama\"\n"
              "\n"
              "[backend.chat_api.ollama]\n"
              "host = \"http://ollama.invalid\"\n"
              "model = \"llama3\"\n"
              "api_key = \"ollama-secret\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto cfg = get_test_config();
    const auto& chat = cfg.backend.chat_api;

    CHECK(chat.provider == "ollama");
    CHECK(chat.host == "http://ollama.invalid");
    CHECK(chat.model == "llama3");
    CHECK(chat.api_key == "ollama-secret");
    CHECK(chat.api_style == "ollama-chat");
    CHECK(chat.endpoint_path == "/api/chat");

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("unknown chat provider is rejected without implicit config", "[config]") {
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", "future-provider"};

    const char* argv[] = {"app", "--reader-path", input, "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));

    CHECK(!parsed);
    CHECK(parsed.error() == exit_code::usage_error);
}

TEST_CASE("non-positive parallelism is rejected", "[config]") {
    auto config_dir = make_config_dir();
    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};

    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-parallelism", "0",
        "--reader-path", input,
        "--writer-path", output,
    };
    // clang-format on
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));

    CHECK(!parsed);
    CHECK(parsed.error() == exit_code::usage_error);

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("unsupported writer extension is rejected", "[config]") {
    auto config_dir = make_config_dir();
    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};

    const char* argv[] = {"app", "--reader-path", input, "--writer-path", "output.docx"};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));

    CHECK(!parsed);
    CHECK(parsed.error() == exit_code::usage_error);

    std::filesystem::remove_all(config_dir);
}

TEST_CASE("invalid parallelism env keeps prior value", "[config]") {
    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend]\n"
              "parallelism = 3\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar parallelism{"PT_BACKEND_PARALLELISM", "many"};

    auto cfg = get_test_config();

    CHECK(cfg.backend.parallelism == 3);

    std::filesystem::remove_all(config_dir);
}
