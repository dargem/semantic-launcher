#include "src/data/database.hpp"

#include <algorithm>
#include <malloc.h>
#include <optional>
#include <unordered_map>

// No rankers or aggregators should be null
Database::Database(std::vector<WeightedRanker> rankers, std::vector<ToggleableAggregator> aggregators)
    : m_rankers(std::move(rankers)), m_aggregators(std::move(aggregators))
{ reaggregate(); }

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
        aggregator->aggregate(m_files, m_file_membership);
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
        File m_file;
        double m_weighted_score{0.0};
        double m_matched_weight{0.0};
        std::vector<std::optional<double>> m_raw_scores{}; // Indexed parallel to m_rankers
    };

    std::unordered_map<std::string, Candidate> candidates;
    const size_t candidate_pool_size = std::max(n, size_t{50});
    double total_weight = 0.0;

    for (size_t r = 0; r < m_rankers.size(); ++r)
    {
        const auto& weighted_ranker = m_rankers[r];
        if (!weighted_ranker.active()) { continue; }

        total_weight += weighted_ranker.m_weight;
        auto ranker_results = weighted_ranker.m_ranker->get_best(query, candidate_pool_size);

        for (const auto& result : ranker_results)
        {
            const auto& key = result.m_file.m_name;
            const double weighted_score = weighted_ranker.m_weight * static_cast<double>(result.m_score);

            auto [it, inserted] = candidates.try_emplace(key, Candidate{result.m_file});
            auto& candidate = it->second;
            if (inserted) { candidate.m_raw_scores.resize(m_rankers.size()); }

            candidate.m_weighted_score += weighted_score;
            candidate.m_matched_weight += weighted_ranker.m_weight;

            auto& raw = candidate.m_raw_scores[r];
            raw = std::max(raw.value_or(0.0), static_cast<double>(result.m_score));
        }
    }

    if (candidates.empty() || total_weight <= 0.0) { return {}; }

    std::vector<Result> ranked_results;
    ranked_results.reserve(candidates.size());

    for (auto& [_, candidate] : candidates)
    {
        if (candidate.m_matched_weight <= 0.0) { continue; }
        const double normalized_score = candidate.m_weighted_score / candidate.m_matched_weight;
        if (normalized_score <= 0.0) { continue; }

        std::vector<RankerContribution> breakdown;
        breakdown.reserve(m_rankers.size());
        for (size_t r = 0; r < m_rankers.size(); ++r)
        {
            const auto& wr = m_rankers[r];
            const auto& raw = candidate.m_raw_scores[r];
            breakdown.push_back(RankerContribution{
                .m_ranker = std::string(wr.m_ranker->name()),
                .m_weight = wr.m_weight,
                .m_enabled = wr.active(),
                .m_raw_score = raw,
                .m_contribution = raw ? wr.m_weight * *raw / candidate.m_matched_weight : 0.0,
            });
        }

        ranked_results.push_back(Result{.m_file = std::move(candidate.m_file),
                                        .m_score = static_cast<float>(normalized_score),
                                        .m_breakdown = std::move(breakdown)});
    }

    std::sort(ranked_results.begin(),
              ranked_results.end(),
              [](const Result& a, const Result& b) { return a.m_score > b.m_score; });

    if (ranked_results.size() > n) { ranked_results.resize(n); }

    return ranked_results;
}