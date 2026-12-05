#pragma once

#include "src/ranker/word_ranker.hpp"
#include <string>
#include <string_view>
#include <vector>

// Matches query words against the words of file descriptions. Very short query words and filler words are skipped:
// they match too much description text to mean anything.
class FuzzyDescRanker : public WordRanker
{
public:
    std::string_view name() const override { return "Fuzzy (description)"; }

protected:
    std::vector<std::string> words_of(const File& file) const override;
    bool use_query_word(std::string_view word) const override;
};
