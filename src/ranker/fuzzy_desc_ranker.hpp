#pragma once

#include "src/ranker/i_ranker.hpp"
#include <string>
#include <vector>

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
    std::vector<std::string> m_keys; // Lowercased m_description, parallel to m_files' data order
};
