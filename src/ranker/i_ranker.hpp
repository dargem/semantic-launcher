#pragma once

#include "src/data/result.hpp"
#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

// A file a ranker matched: its index in the files given to build_index, and how well it matched
struct Match
{
    size_t m_id{0};
    float m_score{0.0f}; // [0, 1], 1 is ideal
};

class IRanker
{
public:
    virtual ~IRanker() = default;

    // Called once the database has aggregated all files. Match ids index into this vector.
    virtual void build_index(const std::vector<File>& files) = 0;

    // Returns the best n matches for the query, sorted descending by score
    virtual std::vector<Match> get_best(std::string_view query, size_t n) const = 0;

    // Human readable name, shown in the per-ranker score breakdown
    virtual std::string_view name() const = 0;

    // A query-independent preference for a file in [0, 1], such as how often it's launched. While a ranker with
    // has_prior() is active, each matched file's fused score is boosted by up to configs::PRIOR_BOOST times this.
    virtual double prior(size_t /*id*/) const { return 0.0; }
    virtual bool has_prior() const { return false; }

protected:
    // Keeps the n best matches, sorted descending by score
    static std::vector<Match> top_n(std::vector<Match> matches, size_t n)
    {
        const size_t count = std::min(n, matches.size());
        std::partial_sort(matches.begin(),
                          matches.begin() + static_cast<std::ptrdiff_t>(count),
                          matches.end(),
                          [](const Match& a, const Match& b) { return a.m_score > b.m_score; });
        matches.resize(count);
        return matches;
    }
};
