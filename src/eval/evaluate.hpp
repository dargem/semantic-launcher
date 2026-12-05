#pragma once

#include <filesystem>

// Runs every labelled query in `queries_path` (format described at the top of eval/queries.tsv) through
// Database::get_best and prints nDCG@7, top-1 accuracy and MRR per query type, then the queries whose top result
// was wrong. Uses the startup rankers and weights, and reports twice: with the default sources, then with every
// applicable aggregator turned on. Returns a process exit code.
int run_evaluation(const std::filesystem::path& queries_path);
