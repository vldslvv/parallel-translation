#include "sentence_splitter.hpp"
#include "readers/reader.hpp"

#include <optional>
#include <string>
#include <utility>

std::optional<std::string> read_sentence(ReaderState& state) {
    std::string sentence;
    bool prev_was_newline = false;

    while (state.next_chunk) {
        if (state.offset == state.chunk.size()) {
            auto chunk = state.next_chunk();
            if (!chunk) {
                state.next_chunk = nullptr;
                break;
            }
            state.chunk = std::move(*chunk);
            state.offset = 0;
            continue;
        }

        const char c = state.chunk[state.offset++];
        if (c == '\n') {
            if (prev_was_newline && !sentence.empty()) {
                break;
            }
            if (!sentence.empty())
                sentence += ' ';
            prev_was_newline = true;
            continue;
        }
        prev_was_newline = false;
        if (sentence.empty() && (c == ' ' || c == '\t'))
            continue;
        sentence += c;
        if (c == '.' || c == '!' || c == '?')
            return sentence;
    }

    while (!sentence.empty() && sentence.back() == ' ')
        sentence.pop_back();
    if (sentence.empty())
        return std::nullopt;
    return sentence;
}
