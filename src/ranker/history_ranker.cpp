#include "src/ranker/history_ranker.hpp"

#include "src/configs.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
// [0, 1] from hours played (0.5 at configs::STEAM_PLAYTIME_HALF_PRIOR_HOURS), halved for a game left unplayed for
// long: a favourite from years ago still counts for something
double playtime_prior(const File& file, int64_t now)
{
    if (file.m_playtime_minutes == 0) { return 0.0; }
    const double hours = file.m_playtime_minutes / 60.0;
    const double played = 1.0 - std::exp2(-hours / configs::STEAM_PLAYTIME_HALF_PRIOR_HOURS);
    const double days_since = file.m_last_played > 0 ? std::max<double>(now - file.m_last_played, 0.0) / 86400.0 : 0.0;
    const double recency =
        file.m_last_played > 0 ? std::exp2(-days_since / configs::STEAM_RECENCY_HALF_LIFE_DAYS) : 0.0;
    return played * (0.5 + 0.5 * recency);
}
} // namespace

HistoryRanker::HistoryRanker(std::shared_ptr<const LaunchHistory> history) : m_history(std::move(history)) {}

void HistoryRanker::build_index(const std::vector<File>& files)
{
    const int64_t now = LaunchHistory::now();
    m_ids.clear();
    m_names.clear();
    m_external_priors.clear();
    for (size_t i = 0; i < files.size(); ++i)
    {
        m_ids.try_emplace(files[i].m_name, i);
        m_names.push_back(files[i].m_name);
        m_external_priors.push_back(playtime_prior(files[i], now));
    }
}

std::vector<Match> HistoryRanker::get_best(std::string_view query, size_t n) const
{
    const std::string normalized = LaunchHistory::normalize(query);
    if (normalized.empty() || n == 0) { return {}; }

    std::unordered_map<size_t, double> best; // File id -> score
    for (const auto& pick : m_history->related_picks(normalized))
    {
        const auto id = m_ids.find(pick.m_app);
        if (id == m_ids.end()) { continue; } // No longer installed

        // Picked once: 0.75, twice: 0.875, ...
        const double strength = 1.0 - std::exp2(-(pick.m_count + 1.0));
        // A recorded query longer or shorter than this one counts by how much of it was typed
        const double overlap = static_cast<double>(std::min(pick.m_query.size(), normalized.size())) /
                               static_cast<double>(std::max(pick.m_query.size(), normalized.size()));
        double& score = best[id->second];
        score = std::max(score, strength * overlap);
    }

    std::vector<Match> matches;
    matches.reserve(best.size());
    for (const auto& [id, score] : best) { matches.push_back({.m_id = id, .m_score = static_cast<float>(score)}); }
    return top_n(std::move(matches), n);
}

double HistoryRanker::prior(size_t id) const
{
    if (id >= m_names.size()) { return 0.0; }
    return std::max(m_history->launch_prior(m_names[id]), m_external_priors[id]);
}
