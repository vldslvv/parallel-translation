#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <httplib.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <stdexcept>
#include <string>
#include <thread>

#include "app.hpp"
#include "config.hpp"
#include "config_helpers.hpp"
#include "test_helpers.hpp"
#include "translators/chat_api.hpp"

using test_assets::input;
using test_assets::output;

namespace {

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

} // namespace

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

    auto translator = make_chat_api_translator(cfg, "la", "en");

    CHECK(translator.function({"Salve"}) == "Hello");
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

    auto translator = make_chat_api_translator(cfg, "la", "en");

    CHECK(translator.function({"Salve"}) == "Hello");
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

    auto translator = make_chat_api_translator(cfg, "la", "en");

    CHECK(translator.function({"Salve"}) == "Hello");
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
        CHECK(body["system"].get<std::string>().contains("Translate the text from la to en."));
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

    auto translator = make_chat_api_translator(cfg, "la", "en");

    CHECK(translator.function({"Salve"}) == "Hello");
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
        (void)make_chat_api_translator(cfg, "la", "en");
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
        (void)make_chat_api_translator(cfg, "la", "en");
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
        (void)make_chat_api_translator(cfg, "la", "en");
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
        (void)make_chat_api_translator(cfg, "la", "en");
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
            const auto prompt = body["messages"][0]["content"].get<std::string>();
            CHECK(prompt.contains("Translate the text from French to Spanish."));
            CHECK_FALSE(prompt.contains("English"));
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
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "chat-api",
        "--postprocessor-provider", "none",
        "--backend-parallelism", "1",
        "--backend-chat-provider", "openrouter",
        "--backend-chat-host", server_host.c_str(),
        "--backend-chat-model", "cli-model",
        "--backend-source-lang", "French",
        "--backend-target-lang", "Spanish",
        "--backend-chat-api-key", "cli-key",
        "--reader-path", input,
        "--writer-path", output,
    };
    // clang-format on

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
            CHECK(body["system"].get<std::string>().contains("Translate the text from la to en."));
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
    EnvVar source_lang{"PT_BACKEND_SOURCE_LANG", nullptr};
    EnvVar target_lang{"PT_BACKEND_TARGET_LANG", nullptr};

    auto server_host = test_server.host();
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "chat-api",
        "--postprocessor-provider", "none",
        "--backend-parallelism", "1",
        "--backend-chat-host", server_host.c_str(),
        "--backend-chat-model", "anthropic/claude-sonnet-4",
        "--backend-chat-api-key", "cli-key",
        "--reader-path", input,
        "--writer-path", output,
    };
    // clang-format on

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
    // clang-format off
    const char* argv[] = {
        "app",
        "--backend-provider", "chat-api",
        "--postprocessor-provider", "none",
        "--backend-parallelism", "1",
        "--backend-chat-provider", "opencode",
        "--backend-chat-host", server_host.c_str(),
        "--backend-chat-model", "cli-opencode-model",
        "--backend-chat-api-key", "cli-opencode-key",
        "--reader-path", input,
        "--writer-path", output,
    };
    // clang-format on

    CHECK(run(std::size(argv), const_cast<char**>(argv)) == 0);
    CHECK(called);

    std::remove(output);
    std::filesystem::remove_all(config_dir);
}
