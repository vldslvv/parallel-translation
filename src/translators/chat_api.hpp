#pragma once
#include "config.hpp"
#include "graph/text_translation/types.hpp"

TextTransform make_chat_api_latin_to_english_translator(const ChatApiConfig& cfg);

TextTransform make_chat_api_macron_translator(const ChatApiConfig& cfg);
