#include "src/data/database.hpp"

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
        double m_weighted_score{0.0};
        double m_matched_weight{0.0};
        std::vector<std::optional<double>> m_raw_scores{}; // Indexed parallel to m_rankers
        double m_score{0.0};                               // Fused, filled in once every ranker has run
    };

    std::unordered_map<size_t, Candidate> candidates; // File id -> candidate
    const size_t candidate_pool_size = std::max(n, size_t{50});

    for (size_t r = 0; r < m_rankers.size(); ++r)
    {
        const auto& weighted_ranker = m_rankers[r];
        if (!weighted_ranker.active()) { continue; }

        for (const auto& match : weighted_ranker.m_ranker->get_best(query, candidate_pool_size))
        {
            if (match.m_id >= m_files.size()) { continue; } // Rankers are indexed from m_files, so never expected

            auto& candidate = candidates[match.m_id];
            if (candidate.m_raw_scores.empty()) { candidate.m_raw_scores.resize(m_rankers.size()); }

            const double score = static_cast<double>(match.m_score);
            candidate.m_weighted_score += weighted_ranker.m_weight * score;
            candidate.m_matched_weight += weighted_ranker.m_weight;
            candidate.m_raw_scores[r] = score;
        }
    }

    // Normalize by the weight of the rankers that returned each candidate, then keep the n best
    std::vector<std::pair<size_t, const Candidate*>> ranked;
    ranked.reserve(candidates.size());
    for (auto& [id, candidate] : candidates)
    {
        if (candidate.m_matched_weight <= 0.0) { continue; }
        candidate.m_score = candidate.m_weighted_score / candidate.m_matched_weight;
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
            const auto& raw = candidate->m_raw_scores[r];
            breakdown.push_back(RankerContribution{
                .m_ranker = std::string(wr.m_ranker->name()),
                .m_weight = wr.m_weight,
                .m_enabled = wr.active(),
                .m_raw_score = raw,
                .m_contribution = raw ? wr.m_weight * *raw / candidate->m_matched_weight : 0.0,
            });
        }

        results.push_back(Result{.m_file = m_files[id],
                                 .m_score = static_cast<float>(candidate->m_score),
                                 .m_breakdown = std::move(breakdown)});
    }
    return results;
}
