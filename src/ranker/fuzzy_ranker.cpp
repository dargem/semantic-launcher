#include "src/ranker/fuzzy_ranker.hpp"

#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <utility>

void FuzzyRanker::build_index(const std::vector<File>& files)
{
    m_targets.clear();
    m_targets.reserve(files.size());
    for (const auto& file : files) { m_targets.push_back(fuzzy_match::make_target(file.m_name)); }
}

std::vector<Match> FuzzyRanker::get_best(std::string_view query, size_t n) const
{
    if (m_targets.empty() || query.empty() || n == 0) { return {}; }

    const fuzzy_match::QueryMatcher matcher(text_utils::to_lower(query));

    std::vector<Match> scored;
    for (size_t i = 0; i < m_targets.size(); ++i)
    {
        const double score = matcher.name_score(m_targets[i]);
        if (score > 0.0) { scored.push_back({.m_id = i, .m_score = static_cast<float>(score)}); }
    }

    return top_n(std::move(scored), n);
}
