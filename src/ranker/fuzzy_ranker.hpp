#pragma once

#include "src/ranker/fuzzy_match.hpp"
#include "src/ranker/i_ranker.hpp"
#include <vector>

// Matches the query against file names: letters in order (prefixes, word starts, abbreviations), falling back
// to typo tolerance when they aren't all found
class FuzzyRanker : public IRanker
{
public:
    FuzzyRanker() = default;
    ~FuzzyRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Result> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Fuzzy (name)"; }

private:
    const std::vector<File>* m_files{nullptr};
    std::vector<fuzzy_match::Target> m_targets; // Prepared m_name per file, parallel to *m_files
};
