#pragma once

#include "src/ranker/word_ranker.hpp"
#include <string>
#include <string_view>
#include <vector>

// Matches query words against each file's keywords (File::m_keywords: a .desktop file's Keywords= and GenericName=,
// a Steam game's store tags). Keywords are picked by hand, which changes three things compared to descriptions:
// - Their short words ("vm", "3d") mean something, so query words of any length take part (short ones only match
//   a keyword word exactly)
// - They are exact terms, so typos aren't matched: one edit turns too many query words into some keyword
//   ("world" -> "Word")
// - A keyword list is short, so matching only some of the query words is weak evidence: scores are scaled by the
//   share of query words matched
class KeywordRanker : public WordRanker
{
public:
    std::string_view name() const override { return "Keywords"; }

protected:
    std::vector<std::string> words_of(const File& file) const override;
    bool use_query_word(std::string_view word) const override;
    bool allow_typos() const override { return false; }
    bool scale_by_coverage() const override { return true; }
};
