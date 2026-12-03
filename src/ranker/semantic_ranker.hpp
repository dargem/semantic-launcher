#pragma once

#include "src/embedder/embedder.hpp"
#include "src/ranker/i_ranker.hpp"
#include <string>
#include <unordered_map>
#include <usearch/index.hpp>
#include <usearch/index_dense.hpp>
#include <vector>

class SemanticRanker : public IRanker
{
public:
    explicit SemanticRanker(Embedder embedder);
    ~SemanticRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Result> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Semantic"; }

private:
    Embedder m_embedder;
    unum::usearch::index_dense_t m_vector_db;
    const std::vector<File>* m_files{nullptr};

    // description -> embedding, so rebuilding after re-aggregation only embeds new descriptions
    std::unordered_map<std::string, std::vector<float>> m_embedding_cache;
};
