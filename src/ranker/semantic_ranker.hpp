#pragma once

#include "src/embedder/embedder.hpp"
#include "src/ranker/i_ranker.hpp"
#include <string>
#include <unordered_map>
#include <vector>

class SemanticRanker : public IRanker
{
public:
    explicit SemanticRanker(Embedder embedder);
    ~SemanticRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Match> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Semantic"; }

private:
    Embedder m_embedder;
    size_t m_dimensions;

    // Indexed files' embeddings, one row of m_dimensions floats each, and the file id of each row
    std::vector<float> m_vectors;
    std::vector<size_t> m_ids;

    // Embedded text -> embedding, so rebuilding after re-aggregation only embeds new texts
    std::unordered_map<std::string, std::vector<float>> m_embedding_cache;
};
