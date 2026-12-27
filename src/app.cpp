#include "app.hpp"

#include <exception>
#include <expected>
#include <spdlog/spdlog.h>
#include <utility>

#include "common/exit_codes.hpp"
#include "config.hpp"
#include "formatters/formatter.hpp"
#include "graph/text_translation/graph.hpp"
#include "graph/text_translation/types.hpp"
#include "readers/reader.hpp"
#include "readers/sentence_splitter.hpp"
#include "translators/chat_api.hpp"
#include "translators/morpheus.hpp"
#include "translators/translator.hpp"
#include "writers/writer.hpp"

namespace {

std::expected<TextInput, int> get_reader(const ReaderConfig& config) {
    if (config.format == "txt") {
        return TextInput{read_sentence, txt_reader(config.path)};
    }
    if (config.format == "pdf") {
        return TextInput{read_sentence, pdf_reader(config.path)};
    }

    spdlog::error("unsupported reader format: {}", config.format);
    return std::unexpected(exit_code::usage_error);
}

std::expected<TextTransform, int> get_translator(const BackendConfig& config) {
    if (config.provider == "stub") {
        return make_stub_translator();
    }
    if (config.provider == "pass") {
        return make_pass_translator();
    }
    if (config.provider == "chat-api") {
        try {
            return make_chat_api_latin_to_english_translator(config.chat_api);
        } catch (const std::exception& e) {
            spdlog::error("{}", e.what());
            return std::unexpected(exit_code::usage_error);
        }
    }

    spdlog::error("unknown backend provider: {}", config.provider);
    return std::unexpected(exit_code::usage_error);
}

std::expected<TextTransform, int> get_postprocessor(const PostprocessingConfig& config) {
    if (config.provider == "morpheus") {
        return make_morpheus_macron_translator(config.breves);
    }
    if (config.provider == "chat-api") {
        try {
            return make_chat_api_macron_translator(config.chat_api);
        } catch (const std::exception& e) {
            spdlog::error("{}", e.what());
            return std::unexpected(exit_code::usage_error);
        }
    }
    if (config.provider == "none") {
        return make_pass_translator();
    }

    spdlog::error("unknown postprocessor provider: {}", config.provider);
    return std::unexpected(exit_code::usage_error);
}

std::expected<TextSink, int> get_writer(const WriterConfig& config) {
    if (config.format == "txt") {
        return txt_writer(config.path, plain_formatter);
    }
    if (config.format == "pdf") {
        return pdf_writer(config.path);
    }

    spdlog::error("unsupported writer format: {}", config.format);
    return std::unexpected(exit_code::usage_error);
}

} // namespace

int run(int argc, char* argv[]) try {
    auto parsed = get_config(argc, argv);
    if (!parsed) {
        return parsed.error();
    }
    // Resolved config is read-only for the rest of the run.
    const Config& config = parsed.value();

    if (config.backend.parallelism != 1) {
        spdlog::error("sequential graph execution requires backend parallelism of 1");
        return exit_code::usage_error;
    }

    auto reader = get_reader(config.reader);
    if (!reader) {
        return reader.error();
    }
    auto translator = get_translator(config.backend);
    if (!translator) {
        return translator.error();
    }
    auto postprocessor = get_postprocessor(config.postprocessing);
    if (!postprocessor) {
        return postprocessor.error();
    }

    auto writer = get_writer(config.writer);
    if (!writer) {
        return writer.error();
    }

    return run_translation_graph(std::move(*reader), std::move(*postprocessor),
                                 std::move(*translator), std::move(*writer));
} catch (const TextReadError& e) {
    spdlog::error("{}", e.what());
    return exit_code::input_error;
} catch (const std::exception& e) {
    spdlog::error("{}", e.what());
    return exit_code::runtime_error;
}
