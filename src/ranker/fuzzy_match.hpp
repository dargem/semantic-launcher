#pragma once

#include <rapidfuzz/distance/OSA.hpp>
#include <string>
#include <string_view>
#include <vector>

// Scoring shared by the fuzzy rankers. Everything works on lowercased text.
namespace fuzzy_match
{

// A string prepared for matching against queries
struct Target
{
    std::string m_text;               // Lowercased
    std::vector<bool> m_word_starts;  // Per byte of m_text: does a word start there
    std::vector<std::string> m_words; // m_text split into words
};

// Prepares an original-case string; word starts include camelCase humps and letter/digit changes
Target make_target(std::string_view original);

// Splits lowercased text into words (runs of letters, digits and non-ASCII bytes)
std::vector<std::string> split_words(std::string_view text);

// Scores one lowercased query (or query word) against targets
class QueryMatcher
{
public:
    explicit QueryMatcher(std::string query);

    const std::string& query() const { return m_query; }

    // In-order match of the query's letters, with bonuses for consecutive letters and word starts.
    // 1.0 only for an exact match, 0 if the letters can't all be found in order or only scattered
    // (below configs::MIN_NAME_MATCH_SCORE).
    double subsequence_score(const Target& target) const;

    // Typo fallback: the best typo similarity against the whole text or any single word, scaled by
    // configs::TYPO_SCORE_SCALE. 0 below configs::TYPO_SIMILARITY_CUTOFF or for short queries.
    double typo_score(const Target& target) const;

    // subsequence_score, falling back to typo_score
    double name_score(const Target& target) const;

    // Score of the query as a word against one word: 1.0 exact, less for a prefix (query words longer than
    // configs::SHORT_QUERY_LENGTH only), scaled for a typo (query words of 5+ letters, if allow_typo), else 0
    double word_score(std::string_view word, bool allow_typo = true) const;

private:
    double typo_similarity(std::string_view text) const;

    std::string m_query;
    rapidfuzz::CachedOSA<char> m_osa;
};

} // namespace fuzzy_match
