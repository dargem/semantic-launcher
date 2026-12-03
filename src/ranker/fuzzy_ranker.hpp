#pragma once

#include "src/ranker/i_ranker.hpp"
#include <string>
#include <vector>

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
    std::vector<std::string> m_keys; // Lowercased m_name, parallel to m_files' data order
};
