#pragma once

#include "src/data/launch_history.hpp"
#include "src/ranker/i_ranker.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Remembers what was picked for what: typing "mu" and launching fooyin makes fooyin a match for "mu" (and, more
// weakly, for "m" and "mus") next time. Its prior is how much each file gets used, from launches here and, for Steam
// games, Steam's own playtime.
class HistoryRanker : public IRanker
{
public:
    explicit HistoryRanker(std::shared_ptr<const LaunchHistory> history);
    ~HistoryRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Match> get_best(std::string_view query, size_t n) const override;

    double prior(size_t id) const override;
    bool has_prior() const override { return true; }

    std::string_view name() const override { return "Launch history"; }

private:
    std::shared_ptr<const LaunchHistory> m_history;
    std::unordered_map<std::string, size_t> m_ids; // File name -> id, first file of a name wins
    std::vector<std::string> m_names;              // Indexed by id
    std::vector<double> m_external_priors;         // From playtime recorded by other programs, indexed by id
};
