#include "src/engine/defaults.hpp"
#include "src/configs.hpp"
#include "src/ranker/fuzzy_desc_ranker.hpp"
#include "src/ranker/fuzzy_ranker.hpp"
#include "src/ranker/history_ranker.hpp"
#include "src/ranker/keyword_ranker.hpp"
#include "src/ranker/semantic_ranker.hpp"
#include <memory>
#include <stdexcept>

namespace
{
std::unique_ptr<IRanker> make_ranker(configs::RankerKind kind, const std::shared_ptr<const LaunchHistory>& history)
{
    switch (kind)
    {
    case configs::RankerKind::FUZZY_NAME: return std::make_unique<FuzzyRanker>();
    case configs::RankerKind::FUZZY_DESC: return std::make_unique<FuzzyDescRanker>();
    case configs::RankerKind::KEYWORD: return std::make_unique<KeywordRanker>();
    case configs::RankerKind::HISTORY: return std::make_unique<HistoryRanker>(history);
    case configs::RankerKind::SEMANTIC:
        return std::make_unique<SemanticRanker>(Embedder(configs::resolve_model_path()));
    }
    throw std::runtime_error("Unknown ranker kind");
}
} // namespace

std::vector<Database::WeightedRanker> make_default_rankers(std::shared_ptr<const LaunchHistory> history)
{
    std::vector<Database::WeightedRanker> rankers;
    for (const auto& setting : configs::DEFAULT_RANKERS)
    {
        rankers.push_back({.m_ranker = make_ranker(setting.m_kind, history),
                           .m_weight = setting.m_weight,
                           .m_enabled = setting.m_enabled});
    }
    return rankers;
}

std::vector<Database::ToggleableAggregator> make_default_aggregators()
{
    std::vector<Database::ToggleableAggregator> aggregators;
    for (const auto& setting : configs::DEFAULT_AGGREGATORS)
    {
        aggregators.push_back(
            {.m_aggregator = configs::make_aggregator(setting.m_kind), .m_enabled = setting.m_enabled});
    }
    return aggregators;
}
