#pragma once

#include "src/ranker/i_ranker.hpp"
#include <string>
#include <vector>

// Matches query words against the words of file descriptions (exact, prefix or typo). Each query word is
// weighted by how rare it is among the descriptions, so a common word like "file" scores lower than a
// distinctive one like "torrent".
class FuzzyDescRanker : public IRanker
{
public:
    FuzzyDescRanker() = default;
    ~FuzzyDescRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Result> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Fuzzy (description)"; }

private:
    const std::vector<File>* m_files{nullptr};
    std::vector<std::vector<std::string>> m_words; // Lowercased description words per file, parallel to *m_files
    size_t m_described_count{0};                   // Files with a non-empty description
};
