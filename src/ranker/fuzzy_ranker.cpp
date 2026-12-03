#include "src/ranker/fuzzy_ranker.hpp"

#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <utility>

void FuzzyRanker::build_index(const std::vector<File>& files)
{
    m_files = &files;
    m_targets.clear();
    m_targets.reserve(files.size());
    for (const auto& file : files) { m_targets.push_back(fuzzy_match::make_target(file.m_name)); }
}

std::vector<Result> FuzzyRanker::get_best(std::string_view query, size_t n) const
{
    if (!m_files || query.empty() || n == 0) { return {}; }

    const fuzzy_match::QueryMatcher matcher(text_utils::to_lower(query));

    std::vector<std::pair<double, size_t>> scored; // (score, file index)
    for (size_t i = 0; i < m_targets.size(); ++i)
    {
        const double score = matcher.name_score(m_targets[i]);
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
