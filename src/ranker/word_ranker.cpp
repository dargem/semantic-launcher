#include "src/ranker/word_ranker.hpp"

#include "src/ranker/fuzzy_match.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

void WordRanker::build_index(const std::vector<File>& files)
{
    m_words.clear();
    m_words.reserve(files.size());
    m_nonempty_count = 0;
    for (const auto& file : files)
    {
        m_words.push_back(words_of(file));
        if (!m_words.back().empty()) { ++m_nonempty_count; }
    }
}

std::vector<Match> WordRanker::get_best(std::string_view query, size_t n) const
{
    if (query.empty() || n == 0 || m_nonempty_count == 0) { return {}; }

    std::vector<fuzzy_match::QueryMatcher> matchers;
    for (auto& word : fuzzy_match::split_words(text_utils::to_lower(query)))
    {
        if (use_query_word(word)) { matchers.emplace_back(std::move(word)); }
    }
    if (matchers.empty()) { return {}; }

    const size_t file_count = m_words.size();
    std::vector<double> scores(file_count, 0.0);
    std::vector<double> word_matches(file_count);
    std::vector<size_t> matched_words(file_count, 0); // Query words each file matched
    const double nonempty = static_cast<double>(m_nonempty_count);
    const bool typos = allow_typos();

    for (const auto& matcher : matchers)
    {
        // Best match of this query word in each file, and how many files it matches at all
        size_t matching_files = 0;
        for (size_t i = 0; i < file_count; ++i)
        {
            double best = 0.0;
            for (const auto& word : m_words[i]) { best = std::max(best, matcher.word_score(word, typos)); }
            word_matches[i] = best;
            if (best > 0.0)
            {
                ++matching_files;
                ++matched_words[i];
            }
        }
        if (matching_files == 0) { continue; }

        // Inverse document frequency scaled to [0, 1]: 1 for a word only one file has, 0 for one they all have
        const double rarity =
            nonempty > 1.0 ? std::log(nonempty / static_cast<double>(matching_files)) / std::log(nonempty) : 1.0;
        // Noisy-OR: one strong word is enough for a strong score, each further matching word raises it with
        // diminishing returns, unmatched words cost nothing, and the result stays in [0, 1]
        for (size_t i = 0; i < file_count; ++i)
        {
            scores[i] = 1.0 - (1.0 - scores[i]) * (1.0 - rarity * word_matches[i]);
        }
    }

    if (scale_by_coverage())
    {
        const double used_words = static_cast<double>(matchers.size());
        for (size_t i = 0; i < file_count; ++i) { scores[i] *= static_cast<double>(matched_words[i]) / used_words; }
    }

    std::vector<Match> scored;
    for (size_t i = 0; i < file_count; ++i)
    {
        if (scores[i] > 0.0) { scored.push_back({.m_id = i, .m_score = static_cast<float>(scores[i])}); }
    }

    return top_n(std::move(scored), n);
}
