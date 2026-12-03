#pragma once

#include "src/ranker/i_ranker.hpp"
#include <string>
#include <vector>

// Matches query words against the words of file descriptions (exact, prefix or typo). Each query word is
// weighted by how rare it is among the descriptions, so a common word like "file" scores lower than a
// distinctive one like "torrent". Word scores combine as a noisy-OR, so one strong word is enough and extra
// matching words add with diminishing returns, staying within [0, 1].
class FuzzyDescRanker : public IRanker
{
public:
    FuzzyDescRanker() = default;
    ~FuzzyDescRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Match> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Fuzzy (description)"; }

private:
    std::vector<std::vector<std::string>> m_words; // Lowercased description words per file, indexed by file id
    size_t m_described_count{0};                   // Files with a non-empty description
};
