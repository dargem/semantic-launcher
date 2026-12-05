#include "src/ranker/keyword_ranker.hpp"

#include "src/configs.hpp"
#include "src/ranker/fuzzy_match.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <unordered_set>

std::vector<std::string> KeywordRanker::words_of(const File& file) const
{
    // Multi-word keywords ("file management") are matched word by word; a word repeated across keywords counts once
    std::vector<std::string> words;
    std::unordered_set<std::string> seen;
    for (const auto& keyword : file.m_keywords)
    {
        for (auto& word : fuzzy_match::split_words(text_utils::to_lower(keyword)))
        {
            if (seen.insert(word).second) { words.push_back(std::move(word)); }
        }
    }
    return words;
}

bool KeywordRanker::use_query_word(std::string_view word) const
{ return !std::ranges::contains(configs::DESCRIPTION_STOP_WORDS, word); }
