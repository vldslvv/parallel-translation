#include "chat_api.hpp"
#include "config.hpp"
#include "graph/text_translation/types.hpp"
#include "text/text.hpp"

#include <cstddef>
#include <format>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <stdexcept>
#include <string>
#include <string_view>

#include <spdlog/spdlog.h>
#include <utility>

namespace {

constexpr std::string_view translation_prompt =
    "Translate the text from {} to {}.\n"
    "Rules:\n"
    "- Return only the translation, no preamble, commentary, or explanation.\n"
    "- Preserve the paragraph and line structure of the original.\n"
    "- Do not add interpretive notes, alternative readings, or parenthetical remarks.";

constexpr std::string_view add_macrons_to_latin_prompt =
    "You add macrons to Latin vowels (a\u2192\u0101, e\u2192\u0113, i\u2192\u012b, o\u2192\u014d, "
    "u\u2192\u016b).\n"
    "Rules:\n"
    "- Preserve every word, punctuation mark, and whitespace exactly as given.\n"
    "- Do not add, remove, reorder, or alter any word.\n"
    "- Do not correct typos or grammar.\n"
    "- The output must have the same number of words as the input.\n"
    "- Return only the marked-up text, nothing else.\n\n"
    "Example:\n"
    "Input: Gallia est omnis divisa in partes tres.\n"
    "Output: Gallia est omnis d\u012bv\u012bsa in part\u0113s tr\u0113s.";

std::string trim_right(std::string result) {
    auto end = result.find_last_not_of(" \t\n\r\f\v");
    if (end != std::string::npos)
        result.erase(end + 1);
    else
        result.clear();
    return result;
}

struct ChatApiRequest {
    httplib::Headers headers;
    nlohmann::json body;
};

struct ChatApiStyle {
    std::string_view name;
    ChatApiRequest (*make_request)(const ChatApiConfig& cfg,
                                   std::string_view prompt,
                                   std::string_view text);
    std::string (*response_content)(const std::string& body);
};

httplib::Headers auth_headers(const ChatApiConfig& cfg) {
    httplib::Headers headers;
    if (!cfg.api_key.empty())
        headers.emplace("Authorization", "Bearer " + cfg.api_key);
    return headers;
}

nlohmann::json chat_messages(std::string_view prompt, std::string_view text) {
    return nlohmann::json::array({
        {{"role", "system"}, {"content", std::string{prompt}}},
        {{"role", "user"}, {"content", std::string{text}}},
    });
}

ChatApiRequest
make_ollama_chat_request(const ChatApiConfig& cfg, std::string_view prompt, std::string_view text) {
    return ChatApiRequest{
        .headers = auth_headers(cfg),
        .body =
            {
                {"model", cfg.model},
                {"messages", chat_messages(prompt, text)},
                {"stream", false},
            },
    };
}

std::string ollama_chat_response_content(const std::string& body) {
    auto json = nlohmann::json::parse(body);
    return json["message"]["content"].get<std::string>();
}

ChatApiRequest make_openai_chat_completions_request(const ChatApiConfig& cfg,
                                                    std::string_view prompt,
                                                    std::string_view text) {
    return ChatApiRequest{
        .headers = auth_headers(cfg),
        .body =
            {
                {"model", cfg.model},
                {"messages", chat_messages(prompt, text)},
                {"stream", false},
            },
    };
}

std::string openai_chat_completions_response_content(const std::string& body) {
    auto json = nlohmann::json::parse(body);
    return json["choices"][0]["message"]["content"].get<std::string>();
}

ChatApiRequest make_anthropic_messages_request(const ChatApiConfig& cfg,
                                               std::string_view prompt,
                                               std::string_view text) {
    return ChatApiRequest{
        .headers = auth_headers(cfg),
        .body =
            {
                {"model", cfg.model},
                {"system", std::string{prompt}},
                {
                    "messages",
                    nlohmann::json::array({{{"role", "user"}, {"content", std::string{text}}}}),
                },
                {"stream", false},
            },
    };
}

std::string anthropic_messages_response_content(const std::string& body) {
    auto json = nlohmann::json::parse(body);
    std::string content;
    for (const auto& block : json["content"]) {
        if (block.value("type", "") == "text")
            content += block["text"].get<std::string>();
    }
    return content;
}

const ChatApiStyle& chat_api_style(const ChatApiConfig& cfg) {
    static const ChatApiStyle ollama_chat{
        .name = "ollama-chat",
        .make_request = make_ollama_chat_request,
        .response_content = ollama_chat_response_content,
    };
    static const ChatApiStyle openai_chat_completions{
        .name = "openai-chat-completions",
        .make_request = make_openai_chat_completions_request,
        .response_content = openai_chat_completions_response_content,
    };
    static const ChatApiStyle anthropic_messages{
        .name = "anthropic-messages",
        .make_request = make_anthropic_messages_request,
        .response_content = anthropic_messages_response_content,
    };

    if (cfg.provider == "openrouter" && cfg.api_key.empty())
        throw std::runtime_error{"chat-api: OpenRouter requires an API key"};
    if (cfg.provider == "opencode" && cfg.api_key.empty())
        throw std::runtime_error{"chat-api: OpenCode requires an API key"};

    if (cfg.api_style == ollama_chat.name)
        return ollama_chat;
    if (cfg.api_style == openai_chat_completions.name)
        return openai_chat_completions;
    if (cfg.api_style == anthropic_messages.name)
        return anthropic_messages;
    throw std::runtime_error{"chat-api: unknown api style: " + cfg.api_style};
}

std::string request_completion(const ChatApiConfig& cfg,
                               const ChatApiStyle& style,
                               std::string_view prompt,
                               std::string_view text) {
    // TODO: Consider reusing an httplib::Client across calls so repeated remote requests can
    // keep connections alive. If Translator calls become concurrent, guard shared client state
    // or use one client per worker/thread.
    httplib::Client client{cfg.host};

    auto request = style.make_request(cfg, prompt, text);

    spdlog::debug("chat-api: provider={} style={} POST {} model={} text_len={}\n  request: {}",
                  cfg.provider, style.name, cfg.endpoint_path, cfg.model, text.size(), text);
    auto res =
        client.Post(cfg.endpoint_path, request.headers, request.body.dump(), "application/json");

    if (!res)
        throw std::runtime_error{"chat-api: no response from " + cfg.host};
    if (res->status != 200)
        throw std::runtime_error{"chat-api: HTTP " + std::to_string(res->status) + " — " +
                                 res->body};

    spdlog::debug("chat-api: got response status={} body_len={}", res->status, res->body.size());
    auto result = style.response_content(res->body);
    spdlog::debug("chat-api: response content: {}", result);
    return trim_right(std::move(result));
}

} // namespace

TextTransform make_chat_api_translator(const ChatApiConfig& cfg,
                                       std::string_view source_lang,
                                       std::string_view target_lang) {
    // chat_api_style returns a reference to a static style object.
    return TextTransform{
        [cfg, style = &chat_api_style(cfg),
         prompt = std::format(translation_prompt, source_lang, target_lang)](const auto& inputs) {
            return request_completion(cfg, *style, prompt, inputs.at(0));
        },
    };
}

TextTransform make_chat_api_macron_translator(const ChatApiConfig& cfg) {
    // TODO: consider using a dictionary for looking up macrons.

    // Whenever we can, we should verify LLM output, and in this case we can superficially do so.
    // While we cannot verify if macrons were placed correctly (unless we use a dictionary),
    // we can verify that the original text hasn't changed, only macrons were added.
    // Compare word by word and place original word in brackets if pair of words mismatch.
    return TextTransform{
        [cfg, style = &chat_api_style(cfg)](const auto& inputs) {
            const auto& original = inputs.at(0);
            auto translation =
                request_completion(cfg, *style, add_macrons_to_latin_prompt, original);

            // Verify that original text is the same as translated, except for macrons
            auto original_split = split_words(original);
            auto translated_split = split_words(translation);

            if (original_split.words.size() != translated_split.words.size()) {
                spdlog::warn(
                    "chat-api macron: word count mismatch\n  original:   {}\n  translated: {}",
                    original, translation);
                throw std::runtime_error(
                    "When splitting words, found mismatch between word count of "
                    "original_words and split_words");
            }
            if (original_split.separators.size() != translated_split.separators.size()) {
                spdlog::warn(
                    "chat-api macron: separator count mismatch\n  original:   {}\n  translated: {}",
                    original, translation);
                throw std::runtime_error(
                    "When splitting words, found mismatch between separator count "
                    "of original_words and split_words");
            }
            for (size_t i = 0; i < original_split.words.size(); i++) {
                if (!compare_words(original_split.words[i], translated_split.words[i])) {
                    spdlog::warn("chat-api macron: word mismatch at index {}: '{}' -> '{}'\n  "
                                 "original:   {}\n  translated: {}",
                                 i, original_split.words[i], translated_split.words[i], original,
                                 translation);
                    translated_split.words[i] += "[" + original_split.words[i] + "]";
                }
            }
            return reconstruct(translated_split);
        },
    };
}
