#pragma once

#include "src/data/result.hpp"
#include "src/data/sources/i_aggregate.hpp"
#include "src/ranker/i_ranker.hpp"
#include "src/utils/index_vector.hpp"
#include <cassert>
#include <cstddef>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

// Manages searchable files, the aggregators that discover them and the rankers that search them.
// Not thread safe: reaggregate() must not run concurrently with get_best().
class Database
{
public:
    struct WeightedRanker
    {
        std::unique_ptr<IRanker> m_ranker;
        double m_weight{1.0};
        bool m_enabled{true};

        bool active() const { return m_enabled && m_weight > 0.0; }
    };

    struct ToggleableAggregator
    {
        std::unique_ptr<IAggregate> m_aggregator;
        bool m_enabled{true};
    };

    // Aggregates files from the enabled aggregators and builds every ranker's index
    Database(std::vector<WeightedRanker> rankers, std::vector<ToggleableAggregator> aggregators);

    // Queries all active rankers and fuses rankings using Weighted CombSUM
    std::vector<Result> get_best(std::string_view query, size_t n) const;

    const std::vector<WeightedRanker>& rankers() const { return m_rankers; }
    const std::vector<ToggleableAggregator>& aggregators() const { return m_aggregators; }
    size_t file_count() const { return m_files.size(); }

    // Takes effect on the next get_best, no reindexing needed
    void set_ranker_enabled(size_t index, bool enabled);

    // Only flips the flag, call reaggregate() afterwards to apply it
    void set_aggregator_enabled(size_t index, bool enabled);

    // Discards all files and re-runs the enabled aggregators, then rebuilds every ranker's index
    void reaggregate();

private:
    // Managed rankers with weights
    std::vector<WeightedRanker> m_rankers;

    // Sources of files, run in order
    std::vector<ToggleableAggregator> m_aggregators;

    // Sparse set of files
    siv::Vector<File> m_files;

    // Reverse mapping name -> siv::ID
    std::unordered_map<std::string, siv::ID> m_file_membership;
};
