#pragma once

#include <filesystem>

// Runs every labelled query in `queries_path` (format described at the top of eval/sample.tsv) through
// Database::get_best and prints nDCG@7, top-1 accuracy and MRR per query type, then the queries whose top result
// was wrong. Uses the startup rankers and weights; `all_sources` also turns on every aggregator. Returns a process
// exit code.
int run_evaluation(const std::filesystem::path& queries_path, bool all_sources);
