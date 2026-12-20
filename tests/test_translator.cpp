#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <stdlib.h>
#include <string>
#include <thread>
#include <utility>

#include "app.hpp"
#include "common/exit_codes.hpp"
#include "config.hpp"
#include "test_helpers.hpp"
#include "translators/chat_api.hpp"
#include "translators/morpheus.hpp"

namespace {

const char* input = ASSETS_DIR "/latin_example.txt";
const char* output = ASSETS_DIR "/latin_example_out.txt";

class EnvVar {
  public:
    EnvVar(const char* name, const char* value) : name_{name} {
        if (const char* old = std::getenv(name))
            old_ = old;
        if (value != nullptr)
            setenv(name, value, 1);
        else
            unsetenv(name);
    }

    ~EnvVar() {
        if (old_.empty())
            unsetenv(name_.c_str());
        else
            setenv(name_.c_str(), old_.c_str(), 1);
    }

  private:
    std::string name_;
    std::string old_;
};

class TestServer {
  public:
    TestServer() {
        port_ = server_.bind_to_any_port("127.0.0.1");
        if (port_ < 0)
            throw std::runtime_error{"failed to bind test server"};
    }

    ~TestServer() {
        server_.stop();
        if (thread_.joinable())
            thread_.join();
    }

    httplib::Server& server() { return server_; }

    void start() {
        thread_ = std::thread{[this] { server_.listen_after_bind(); }};
    }

    std::string host() const { return "http://127.0.0.1:" + std::to_string(port_); }

  private:
    httplib::Server server_;
    int port_;
    std::thread thread_;
};

std::filesystem::path make_config_dir() {
    auto dir = std::filesystem::temp_directory_path() /
               ("parallel-translation-test-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir / "parallel-translation");
    return dir;
}

Config get_test_config() {
    const char* argv[] = {"app", "--reader-path", input, "--writer-path", output};
    auto parsed = get_config(std::size(argv), const_cast<char**>(argv));
    REQUIRE(parsed.has_value());
    return std::move(parsed).value();
}

} // namespace

TEST_CASE("translates input file to output file", "[integration]") {
    const char* argv[] = {"app",  "--backend-provider", "stub", "--postprocessor-provider",
                          "none", "--reader-path",      input,  "--writer-path",
                          output,};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);

    auto out = read_file(output);
    CHECK(!out.empty());
    // stub replaces every word with "Stub", separators are preserved
    CHECK(out.contains("Stub"));

    std::remove(output);
}

TEST_CASE("morpheus postprocessor handles repeated calls through one translator", "[translator]") {
    auto translate = make_morpheus_macron_translator();

    CHECK(translate("firmamenti.") == "firmāmentī.");
    CHECK(translate("caelum.") == "caelum.");
    CHECK(translate("?!") == "?!");
}

TEST_CASE("morpheus postprocessor preserves unrecognized words mixed with latin", "[translator]") {
    auto translate = make_morpheus_macron_translator();

    CHECK(translate("firmamenti zzzznotlatin.") == "firmāmentī zzzznotlatin.");
}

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

    const char* argv[] = {"app", "--backend-parallelism", "0",   "--reader-path",
                          input, "--writer-path",         output,};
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

TEST_CASE("chat api ollama provider posts to ollama endpoint", "[translator]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/api/chat", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "llama3");
            CHECK(body["stream"] == false);
            CHECK(body["messages"][0]["role"] == "system");
            CHECK(body["messages"][1]["content"] == "Salve");
            res.set_content(R"({"message":{"content":"Hello  "}})", "application/json");
        });
    test_server.start();

    ChatApiConfig cfg;
    cfg.provider = "ollama";
    cfg.host = test_server.host();
    cfg.model = "llama3";
    cfg.api_style = "ollama-chat";
    cfg.endpoint_path = "/api/chat";

    auto translator = make_chat_api_latin_to_english_translator(cfg);

    CHECK(translator("Salve") == "Hello");
    CHECK(called);
}

TEST_CASE("chat api openrouter provider posts to chat completions with bearer auth",
          "[translator]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/api/v1/chat/completions", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            CHECK(req.get_header_value("Authorization") == "Bearer secret-key");
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "google/gemma-4-31b-it");
            CHECK(body["stream"] == false);
            CHECK(body["messages"][1]["content"] == "Salve");
            res.set_content(R"({"choices":[{"message":{"content":"Hello"}}]})", "application/json");
        });
    test_server.start();

    ChatApiConfig cfg;
    cfg.provider = "openrouter";
    cfg.host = test_server.host();
    cfg.model = "google/gemma-4-31b-it";
    cfg.api_key = "secret-key";
    cfg.api_style = "openai-chat-completions";
    cfg.endpoint_path = "/api/v1/chat/completions";

    auto translator = make_chat_api_latin_to_english_translator(cfg);

    CHECK(translator("Salve") == "Hello");
    CHECK(called);
}

TEST_CASE("chat api opencode provider posts to chat completions with bearer auth", "[translator]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/zen/go/v1/chat/completions", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            CHECK(req.get_header_value("Authorization") == "Bearer opencode-key");
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "kimi-k2.6");
            CHECK(body["stream"] == false);
            CHECK(body["messages"][0]["role"] == "system");
            CHECK(body["messages"][1]["content"] == "Salve");
            res.set_content(R"({"choices":[{"message":{"content":"Hello"}}]})", "application/json");
        });
    test_server.start();

    ChatApiConfig cfg;
    cfg.provider = "opencode";
    cfg.host = test_server.host();
    cfg.model = "kimi-k2.6";
    cfg.api_key = "opencode-key";
    cfg.api_style = "openai-chat-completions";
    cfg.endpoint_path = "/zen/go/v1/chat/completions";

    auto translator = make_chat_api_latin_to_english_translator(cfg);

    CHECK(translator("Salve") == "Hello");
    CHECK(called);
}

TEST_CASE("chat api openrouter anthropic style posts to messages with bearer auth",
          "[translator]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post("/api/v1/messages", [&](const httplib::Request& req,
                                                      httplib::Response& res) {
        called = true;
        CHECK(req.get_header_value("Authorization") == "Bearer anthropic-key");
        auto body = nlohmann::json::parse(req.body);
        CHECK(body["model"] == "anthropic/claude-sonnet-4");
        CHECK(body["stream"] == false);
        CHECK(body["system"].get<std::string>().contains("You translate Latin text"));
        REQUIRE(body["messages"].size() == 1);
        CHECK(body["messages"][0]["role"] == "user");
        CHECK(body["messages"][0]["content"] == "Salve");
        res.set_content(
            R"({"content":[{"type":"text","text":"Hel"},{"type":"text","text":"lo  "},{"type":"tool_use","id":"ignored"}]})",
            "application/json");
    });
    test_server.start();

    ChatApiConfig cfg;
    cfg.provider = "openrouter";
    cfg.host = test_server.host();
    cfg.model = "anthropic/claude-sonnet-4";
    cfg.api_key = "anthropic-key";
    cfg.api_style = "anthropic-messages";
    cfg.endpoint_path = "/api/v1/messages";

    auto translator = make_chat_api_latin_to_english_translator(cfg);

    CHECK(translator("Salve") == "Hello");
    CHECK(called);
}

TEST_CASE("chat api openrouter requires an api key", "[translator]") {
    ChatApiConfig cfg;
    cfg.provider = "openrouter";
    cfg.host = "https://openrouter.ai";
    cfg.model = "google/gemma-4-31b-it";
    cfg.api_style = "openai-chat-completions";
    cfg.endpoint_path = "/api/v1/chat/completions";

    try {
        (void)make_chat_api_latin_to_english_translator(cfg);
        FAIL("expected missing API key to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string{e.what()} == "chat-api: OpenRouter requires an API key");
    }
}

TEST_CASE("chat api openrouter anthropic style requires an api key", "[translator]") {
    ChatApiConfig cfg;
    cfg.provider = "openrouter";
    cfg.host = "https://openrouter.ai";
    cfg.model = "anthropic/claude-sonnet-4";
    cfg.api_style = "anthropic-messages";
    cfg.endpoint_path = "/api/v1/messages";

    try {
        (void)make_chat_api_latin_to_english_translator(cfg);
        FAIL("expected missing API key to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string{e.what()} == "chat-api: OpenRouter requires an API key");
    }
}

TEST_CASE("chat api opencode requires an api key", "[translator]") {
    ChatApiConfig cfg;
    cfg.provider = "opencode";
    cfg.host = "https://opencode.ai";
    cfg.model = "kimi-k2.6";
    cfg.api_style = "openai-chat-completions";
    cfg.endpoint_path = "/zen/go/v1/chat/completions";

    try {
        (void)make_chat_api_latin_to_english_translator(cfg);
        FAIL("expected missing API key to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string{e.what()} == "chat-api: OpenCode requires an API key");
    }
}

TEST_CASE("chat api rejects unknown api style", "[translator]") {
    ChatApiConfig cfg;
    cfg.provider = "ollama";
    cfg.host = "http://localhost:11434";
    cfg.model = "llama3";
    cfg.api_style = "future-style";
    cfg.endpoint_path = "/api/chat";

    try {
        (void)make_chat_api_latin_to_english_translator(cfg);
        FAIL("expected unknown API style to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string{e.what()} == "chat-api: unknown api style: future-style");
    }
}

TEST_CASE("cli chat provider selects matching provider config before overrides", "[integration]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/api/v1/chat/completions", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            CHECK(req.get_header_value("Authorization") == "Bearer cli-key");
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "cli-model");
            res.set_content(R"({"choices":[{"message":{"content":"Hello"}}]})", "application/json");
        });
    test_server.start();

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
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto server_host = test_server.host();
    const char* argv[] = {"app",
                          "--backend-provider",
                          "chat-api",
                          "--postprocessor-provider",
                          "none",
                          "--backend-parallelism",
                          "1",
                          "--backend-chat-provider",
                          "openrouter",
                          "--backend-chat-host",
                          server_host.c_str(),
                          "--backend-chat-model",
                          "cli-model",
                          "--backend-chat-api-key",
                          "cli-key",
                          "--reader-path",
                          input,
                          "--writer-path",
                          output,};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);
    CHECK(called);

    std::remove(output);
    std::filesystem::remove_all(config_dir);
}

TEST_CASE("cli openrouter anthropic model override selects messages endpoint", "[integration]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/api/v1/messages", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            CHECK(req.get_header_value("Authorization") == "Bearer cli-key");
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "anthropic/claude-sonnet-4");
            CHECK(body["system"].get<std::string>().contains("You translate Latin text"));
            REQUIRE(body["messages"].size() == 1);
            CHECK(body["messages"][0]["role"] == "user");
            res.set_content(R"({"content":[{"type":"text","text":"Hello friend."}]})",
                            "application/json");
        });
    test_server.start();

    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"openrouter\"\n"
              "\n"
              "[backend.chat_api.openrouter]\n"
              "host = \"https://openrouter.invalid\"\n"
              "model = \"google/gemma-4-31b-it\"\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto server_host = test_server.host();
    const char* argv[] = {"app",
                          "--backend-provider",
                          "chat-api",
                          "--postprocessor-provider",
                          "none",
                          "--backend-parallelism",
                          "1",
                          "--backend-chat-host",
                          server_host.c_str(),
                          "--backend-chat-model",
                          "anthropic/claude-sonnet-4",
                          "--backend-chat-api-key",
                          "cli-key",
                          "--reader-path",
                          input,
                          "--writer-path",
                          output,};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);
    CHECK(called);

    std::remove(output);
    std::filesystem::remove_all(config_dir);
}

TEST_CASE("cli chat provider selects opencode config before overrides", "[integration]") {
    TestServer test_server;
    std::atomic_bool called{false};

    test_server.server().Post(
        "/zen/go/v1/chat/completions", [&](const httplib::Request& req, httplib::Response& res) {
            called = true;
            CHECK(req.get_header_value("Authorization") == "Bearer cli-opencode-key");
            auto body = nlohmann::json::parse(req.body);
            CHECK(body["model"] == "cli-opencode-model");
            res.set_content(R"({"choices":[{"message":{"content":"Hello"}}]})", "application/json");
        });
    test_server.start();

    auto config_dir = make_config_dir();
    std::ofstream config{config_dir / "parallel-translation" / "config.toml"};
    config << "[backend.chat_api]\n"
              "provider = \"ollama\"\n"
              "\n"
              "[backend.chat_api.ollama]\n"
              "host = \"http://ollama.invalid\"\n"
              "model = \"llama3\"\n"
              "\n"
              "[backend.chat_api.opencode]\n"
              "host = \"https://opencode.invalid\"\n"
              "model = \"kimi-k2.6\"\n"
              "api_key = \"from-file\"\n";
    config.close();

    EnvVar xdg{"XDG_CONFIG_HOME", config_dir.c_str()};
    EnvVar provider{"PT_BACKEND_CHAT_PROVIDER", nullptr};
    EnvVar host{"PT_BACKEND_CHAT_HOST", nullptr};
    EnvVar model{"PT_BACKEND_CHAT_MODEL", nullptr};
    EnvVar key{"PT_BACKEND_CHAT_API_KEY", nullptr};

    auto server_host = test_server.host();
    const char* argv[] = {"app",
                          "--backend-provider",
                          "chat-api",
                          "--postprocessor-provider",
                          "none",
                          "--backend-parallelism",
                          "1",
                          "--backend-chat-provider",
                          "opencode",
                          "--backend-chat-host",
                          server_host.c_str(),
                          "--backend-chat-model",
                          "cli-opencode-model",
                          "--backend-chat-api-key",
                          "cli-opencode-key",
                          "--reader-path",
                          input,
                          "--writer-path",
                          output,};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);
    CHECK(called);

    std::remove(output);
    std::filesystem::remove_all(config_dir);
}

TEST_CASE("errors on non-existent input file", "[integration]") {
    const char* argv[] = {"app",
                          "--backend-provider",
                          "stub",
                          "--postprocessor-provider",
                          "none",
                          "--reader-path",
                          ASSETS_DIR // NOLINT(bugprone-suspicious-missing-comma)
                          "/nonexistent.txt",
                          "--writer-path",
                          output,};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == exit_code::input_error);
}

TEST_CASE("errors when parallelism exceeds semaphore capacity", "[integration]") {
    const char* argv[] = {"app",  "--backend-provider",    "stub", "--postprocessor-provider",
                          "none", "--reader-path",         input,  "--writer-path",
                          output, "--backend-parallelism", "1025",};

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == exit_code::usage_error);

    std::remove(output);
}
