#include "src/ranker/fuzzy_desc_ranker.hpp"

#include "src/configs.hpp"
#include "src/ranker/fuzzy_match.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

void FuzzyDescRanker::build_index(const std::vector<File>& files)
{
    m_files = &files;
    m_words.clear();
    m_words.reserve(files.size());
    m_described_count = 0;
    for (const auto& file : files)
    {
        m_words.push_back(fuzzy_match::split_words(text_utils::to_lower(file.m_description)));
        if (!m_words.back().empty()) { ++m_described_count; }
    }
}

std::vector<Result> FuzzyDescRanker::get_best(std::string_view query, size_t n) const
{
    if (!m_files || query.empty() || n == 0 || m_described_count == 0) { return {}; }

    // Very short query words and filler words match too much description text to mean anything
    std::vector<fuzzy_match::QueryMatcher> matchers;
    for (auto& word : fuzzy_match::split_words(text_utils::to_lower(query)))
    {
        if (word.size() <= configs::SHORT_QUERY_LENGTH) { continue; }
        if (std::ranges::contains(configs::DESCRIPTION_STOP_WORDS, std::string_view(word))) { continue; }
        matchers.emplace_back(std::move(word));
    }
    if (matchers.empty()) { return {}; }

    const size_t file_count = m_words.size();
    std::vector<double> scores(file_count, 0.0);
    std::vector<double> word_matches(file_count);
    const double described = static_cast<double>(m_described_count);

    for (const auto& matcher : matchers)
    {
        // Best match of this query word in each description, and how many descriptions it matches at all
        size_t matching_files = 0;
        for (size_t i = 0; i < file_count; ++i)
        {
            double best = 0.0;
            for (const auto& word : m_words[i]) { best = std::max(best, matcher.word_score(word)); }
            word_matches[i] = best;
            if (best > 0.0) { ++matching_files; }
        }
        if (matching_files == 0) { continue; }

        // Inverse document frequency scaled to [0, 1]: 1 for a word only one description has, 0 for one they
        // all have
        const double rarity =
            described > 1.0 ? std::log(described / static_cast<double>(matching_files)) / std::log(described) : 1.0;
        for (size_t i = 0; i < file_count; ++i) { scores[i] += rarity * word_matches[i]; }
    }

    // Average over the query words; one that matches nothing pulls the score down
    std::vector<std::pair<double, size_t>> scored; // (score, file index)
    for (size_t i = 0; i < file_count; ++i)
    {
        // const double score = scores[i] / static_cast<double>(matchers.size());
        // Figure out a better way to do this later, a lot of the time its just keyword matching so / hurts good matches
        const double score = scores[i];
        if (score > 0.0) { scored.emplace_back(score, i); }
    }

    const size_t count = std::min(n, scored.size());
    std::partial_sort(scored.begin(),
                      scored.begin() + static_cast<std::ptrdiff_t>(count),
                      scored.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });

    std::vector<Result> best;
    best.reserve(count);
    for (size_t k = 0; k < count; ++k)
    {
        best.push_back(Result{.m_file = (*m_files)[scored[k].second], .m_score = static_cast<float>(scored[k].first)});
    }
    return best;
}
