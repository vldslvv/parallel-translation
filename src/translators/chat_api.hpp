#pragma once
#include "config.hpp"
#include "graph/text_translation/types.hpp"

#include <string_view>

TextTransform make_chat_api_translator(const ChatApiConfig& cfg,
                                       std::string_view source_lang,
                                       std::string_view target_lang);

TextTransform make_chat_api_macron_translator(const ChatApiConfig& cfg);
