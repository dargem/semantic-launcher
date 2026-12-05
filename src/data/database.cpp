#include "src/data/database.hpp"
#include "src/configs.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <malloc.h>
#include <optional>
#include <unordered_map>

// No rankers or aggregators should be null
Database::Database(std::vector<WeightedRanker> rankers, std::vector<ToggleableAggregator> aggregators)
    : m_rankers(std::move(rankers)), m_aggregators(std::move(aggregators))
{
}

void Database::set_ranker_enabled(size_t index, bool enabled)
{
    if (index < m_rankers.size()) { m_rankers[index].m_enabled = enabled; }
}

void Database::set_aggregator_enabled(size_t index, bool enabled)
{
    if (index < m_aggregators.size()) { m_aggregators[index].m_enabled = enabled; }
}

void Database::reaggregate()
{
    m_files.clear();
    m_file_membership.clear();

    for (const auto& [aggregator, enabled] : m_aggregators)
    {
        if (!enabled || !aggregator->check_applicable()) { continue; }
        // This usually runs on a worker thread, where an escaping exception would terminate the program. The
        // rankers below are rebuilt either way, so their indexes still match m_files.
        try
        {
            aggregator->aggregate(m_files, m_file_membership);
        }
        catch (const std::exception& e)
        {
            std::cerr << "[daemon] Source \"" << aggregator->name() << "\" failed: " << e.what() << '\n';
        }
    }

    // Disabled rankers are indexed too so re-enabling them is instant
    for (auto& wr : m_rankers) { wr.m_ranker->build_index(m_files); }

    malloc_trim(0);
}

std::vector<Result> Database::get_best(std::string_view query, size_t n) const
{
    if (query.empty() || n == 0 || m_rankers.empty()) { return {}; }

    struct Candidate
    {
        double m_rrf_score{0.0};                              // Sum of weight / (k + rank)
        std::vector<std::optional<double>> m_raw_scores{};    // Indexed parallel to m_rankers
        std::vector<std::optional<double>> m_contributions{}; // Unnormalized RRF term per ranker
        double m_score{0.0}; // Normalized fused score, filled in once every ranker has run
    };

    std::unordered_map<size_t, Candidate> candidates; // File id -> candidate
    const size_t candidate_pool_size = std::max(n, size_t{50});
    double active_weight = 0.0;

    for (size_t r = 0; r < m_rankers.size(); ++r)
    {
        const auto& weighted_ranker = m_rankers[r];
        if (!weighted_ranker.active()) { continue; }
        active_weight += weighted_ranker.m_weight;

        auto matches = weighted_ranker.m_ranker->get_best(query, candidate_pool_size);
        // Rankers return best first, but don't rely on it since ranks are all that matter here
        std::stable_sort(
            matches.begin(), matches.end(), [](const auto& a, const auto& b) { return a.m_score > b.m_score; });

        size_t rank = 0;
        for (size_t i = 0; i < matches.size(); ++i)
        {
            const auto& match = matches[i];
            // Tied scores share the rank of the first of them (1, 2, 2, 4, ...)
            if (i == 0 || match.m_score != matches[i - 1].m_score) { rank = i + 1; }
            if (match.m_id >= m_files.size()) { continue; } // Rankers are indexed from m_files, so never expected

            auto& candidate = candidates[match.m_id];
            if (candidate.m_raw_scores.empty())
            {
                candidate.m_raw_scores.resize(m_rankers.size());
                candidate.m_contributions.resize(m_rankers.size());
            }

            const double term = weighted_ranker.m_weight / (configs::RRF_K + static_cast<double>(rank));
            candidate.m_rrf_score += term;
            candidate.m_raw_scores[r] = static_cast<double>(match.m_score);
            candidate.m_contributions[r] = term;
        }
    }

    if (active_weight <= 0.0) { return {}; }

    // Scale to [0, 1]: 1 means every active ranker put this result first
    const double max_rrf_score = active_weight / (configs::RRF_K + 1.0);

    std::vector<std::pair<size_t, const Candidate*>> ranked;
    ranked.reserve(candidates.size());
    for (auto& [id, candidate] : candidates)
    {
        candidate.m_score = candidate.m_rrf_score / max_rrf_score;
        if (candidate.m_score > 0.0) { ranked.emplace_back(id, &candidate); }
    }

    const size_t count = std::min(n, ranked.size());
    std::partial_sort(ranked.begin(),
                      ranked.begin() + static_cast<std::ptrdiff_t>(count),
                      ranked.end(),
                      [](const auto& a, const auto& b) { return a.second->m_score > b.second->m_score; });

    // Only the returned results copy their File and get a score breakdown
    std::vector<Result> results;
    results.reserve(count);
    for (size_t k = 0; k < count; ++k)
    {
        const auto& [id, candidate] = ranked[k];

        std::vector<RankerContribution> breakdown;
        breakdown.reserve(m_rankers.size());
        for (size_t r = 0; r < m_rankers.size(); ++r)
        {
            const auto& wr = m_rankers[r];
            const auto& contribution = candidate->m_contributions[r];
            breakdown.push_back(RankerContribution{
                .m_ranker = std::string(wr.m_ranker->name()),
                .m_weight = wr.m_weight,
                .m_enabled = wr.active(),
                .m_raw_score = candidate->m_raw_scores[r],
                .m_contribution = contribution ? *contribution / max_rrf_score : 0.0,
            });
        }

        results.push_back(Result{.m_file = m_files[id],
                                 .m_score = static_cast<float>(candidate->m_score),
                                 .m_breakdown = std::move(breakdown)});
    }
    return results;
}
