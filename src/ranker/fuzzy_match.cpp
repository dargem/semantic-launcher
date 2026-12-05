#include "src/ranker/fuzzy_match.hpp"

#include "src/configs.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <limits>

namespace fuzzy_match
{
namespace
{
// In-order matching scores each matched letter. Letters that start a word or continue a run of matched letters
// are what a person types on purpose; a letter found mid-word after a gap is mostly coincidence.
constexpr double ANCHORED_LETTER = 1.0;     // Starts a word, or directly follows the previous matched letter
constexpr double LOOSE_LETTER = 0.3;        // Anything else
constexpr double TEXT_START_BONUS = 0.25;   // The first letter of the whole text
constexpr double GAP_OPEN_PENALTY = 0.2;    // Skipping letters between two matched letters...
constexpr double GAP_EXTEND_PENALTY = 0.02; // ...plus this per letter skipped

// Description words are mostly common English, where a one letter typo in a short word usually makes another
// real word ("text" / "next"), so word typos need a longer query word than name typos do
constexpr size_t MIN_WORD_TYPO_LENGTH = 5;

constexpr double NO_MATCH = -std::numeric_limits<double>::infinity();

bool is_word_char(char c)
{
    const auto u = static_cast<unsigned char>(c);
    return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u >= 0x80;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
} // namespace

std::vector<std::string> split_words(std::string_view text)
{
    std::vector<std::string> words;
    std::string current;
    for (char c : text)
    {
        if (is_word_char(c)) { current += c; }
        else if (!current.empty())
        {
            words.push_back(std::move(current));
            current.clear();
        }
    }
    if (!current.empty()) words.push_back(std::move(current));
    return words;
}

Target make_target(std::string_view original)
{
    Target target{.m_text = text_utils::to_lower(original)};
    const std::string_view text = target.m_text;

    // Case humps can only be read off the original if lowercasing kept every byte in place
    const std::string_view cased = original.size() == text.size() ? original : text;

    target.m_word_starts.resize(text.size());
    for (size_t j = 0; j < text.size(); ++j)
    {
        if (!is_word_char(text[j])) { continue; }
        if (j == 0 || !is_word_char(text[j - 1]))
        {
            target.m_word_starts[j] = true;
            continue;
        }
        const char prev = cased[j - 1];
        const char cur = cased[j];
        target.m_word_starts[j] = (is_lower(prev) && is_upper(cur)) || (is_digit(prev) != is_digit(cur));
    }

    target.m_words = split_words(text);
    return target;
}

QueryMatcher::QueryMatcher(std::string query) : m_query(std::move(query)), m_osa(m_query) {}

double QueryMatcher::subsequence_score(const Target& target) const
{
    const std::string_view q = m_query;
    const std::string_view t = target.m_text;
    const size_t m = q.size();
    const size_t n = t.size();
    if (m == 0 || m > n) { return 0.0; }
    if (q == t) { return 1.0; }

    // best[j]: best score for the query letters so far, with the latest one matched at t[j]. Each row keeps the
    // running best of earlier positions (adjusted for the gap) so the whole match is O(m * n).
    std::vector<double> prev(n, NO_MATCH);
    std::vector<double> cur(n, NO_MATCH);
    for (size_t i = 0; i < m; ++i)
    {
        double earlier_best = NO_MATCH; // max over k < j of prev[k] + GAP_EXTEND_PENALTY * (k + 1)
        for (size_t j = 0; j < n; ++j)
        {
            if (i > 0 && j > 0)
            {
                earlier_best = std::max(earlier_best, prev[j - 1] + GAP_EXTEND_PENALTY * static_cast<double>(j));
            }

            cur[j] = NO_MATCH;
            if (t[j] != q[i]) { continue; }

            const double start_bonus = j == 0 ? TEXT_START_BONUS : 0.0;
            const double after_gap = (target.m_word_starts[j] ? ANCHORED_LETTER : LOOSE_LETTER) + start_bonus;
            if (i == 0)
            {
                cur[j] = after_gap; // No penalty for where the match starts, word starts are rewarded instead
                continue;
            }

            // Skipping from an earlier match (k = j - 1 is included, but continuing the run always beats it)
            double best = earlier_best - GAP_EXTEND_PENALTY * static_cast<double>(j) - GAP_OPEN_PENALTY + after_gap;
            // Continuing a run of matched letters
            if (j > 0 && prev[j - 1] != NO_MATCH) { best = std::max(best, prev[j - 1] + ANCHORED_LETTER); }
            cur[j] = best;
        }
        std::swap(prev, cur);
    }

    const double best = *std::max_element(prev.begin(), prev.end());
    if (best <= 0.0) { return 0.0; } // No match, or only stray letters

    // Normalize by a run that starts the text. Covering more of the text ranks higher ("fire": Firefox before
    // Firefox Developer Edition), and stays below 1.0 so an exact match always wins.
    const double reference = static_cast<double>(m) * ANCHORED_LETTER + TEXT_START_BONUS;
    const double coverage = 0.85 + 0.14 * static_cast<double>(m) / static_cast<double>(n);
    const double score = std::min(1.0, best / reference) * coverage;
    return score >= configs::MIN_NAME_MATCH_SCORE ? score : 0.0;
}

double QueryMatcher::typo_similarity(std::string_view text) const
{ return m_osa.normalized_similarity(text, configs::TYPO_SIMILARITY_CUTOFF); }

double QueryMatcher::typo_score(const Target& target) const
{
    if (m_query.size() <= configs::SHORT_QUERY_LENGTH) { return 0.0; }

    double best = typo_similarity(target.m_text);
    for (const auto& word : target.m_words) { best = std::max(best, typo_similarity(word)); }
    return best >= configs::TYPO_SIMILARITY_CUTOFF ? best * configs::TYPO_SCORE_SCALE : 0.0;
}

double QueryMatcher::name_score(const Target& target) const
{
    const double score = subsequence_score(target);
    return score > 0.0 ? score : typo_score(target);
}

double QueryMatcher::word_score(std::string_view word, bool allow_typo) const
{
    if (word == m_query) { return 1.0; }
    // A one or two letter prefix starts too many words to mean anything
    if (m_query.size() <= configs::SHORT_QUERY_LENGTH) { return 0.0; }
    if (word.starts_with(m_query))
    {
        return 0.5 + 0.4 * static_cast<double>(m_query.size()) / static_cast<double>(word.size());
    }
    if (!allow_typo || m_query.size() < MIN_WORD_TYPO_LENGTH) { return 0.0; }

    const double similarity = typo_similarity(word);
    return similarity >= configs::TYPO_SIMILARITY_CUTOFF ? similarity * configs::TYPO_SCORE_SCALE : 0.0;
}

} // namespace fuzzy_match
