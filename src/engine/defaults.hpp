#pragma once

#include "src/data/database.hpp"
#include <vector>

// The rankers and aggregators in configs::DEFAULT_RANKERS / DEFAULT_AGGREGATORS, with their startup weights and
// enabled state. Building the semantic ranker loads the embedding model.
std::vector<Database::WeightedRanker> make_default_rankers();
std::vector<Database::ToggleableAggregator> make_default_aggregators();
