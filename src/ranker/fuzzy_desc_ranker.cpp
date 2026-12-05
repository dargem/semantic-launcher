#include "src/ranker/fuzzy_desc_ranker.hpp"

#include "src/configs.hpp"
#include "src/ranker/fuzzy_match.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>

std::vector<std::string> FuzzyDescRanker::words_of(const File& file) const
{ return fuzzy_match::split_words(text_utils::to_lower(file.m_description)); }

bool FuzzyDescRanker::use_query_word(std::string_view word) const
{ return word.size() > configs::SHORT_QUERY_LENGTH && !std::ranges::contains(configs::DESCRIPTION_STOP_WORDS, word); }
