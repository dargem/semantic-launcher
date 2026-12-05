#pragma once

#include "src/data/database.hpp"
#include "src/data/launch_history.hpp"
#include <memory>
#include <vector>

// The rankers and aggregators in configs::DEFAULT_RANKERS / DEFAULT_AGGREGATORS, with their startup weights and
// enabled state. Building the semantic ranker loads the embedding model; the history ranker reads history.
std::vector<Database::WeightedRanker> make_default_rankers(std::shared_ptr<const LaunchHistory> history);
std::vector<Database::ToggleableAggregator> make_default_aggregators();
