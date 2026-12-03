#include "src/ranker/semantic_ranker.hpp"

#include <algorithm>

using unum::usearch::index_dense_t;
using unum::usearch::metric_kind_t;
using unum::usearch::metric_punned_t;
using unum::usearch::scalar_kind_t;

SemanticRanker::SemanticRanker(Embedder embedder)
    : m_embedder(std::move(embedder)),
      m_vector_db(index_dense_t::make(
          metric_punned_t(m_embedder.get_dimensionality(), metric_kind_t::cos_k, scalar_kind_t::f32_k)))
{
}

void SemanticRanker::build_index(const std::vector<File>& files)
{
    m_files = &files;
    m_vector_db.clear();
    m_vector_db.reserve(files.size());

    for (size_t i{}; i < files.size(); ++i)
    {
        const File& file = files[i];

        if (file.m_description.empty()) { continue; }

        auto it = m_embedding_cache.find(file.m_description);
        if (it == m_embedding_cache.end())
        {
            it = m_embedding_cache.emplace(file.m_description, m_embedder.embed(file.m_description)).first;
        }
        if (it->second.empty()) { continue; } // Embedding failed
        m_vector_db.add(i, it->second.data());
    }
}

std::vector<Result> SemanticRanker::get_best(std::string_view query, size_t n) const
{
    if (!m_files || query.empty() || n == 0 || m_vector_db.size() == 0) { return {}; }

    auto embedding = m_embedder.embed(query);
    if (embedding.empty()) { return {}; }
    auto results = m_vector_db.search(embedding.data(), n);

    std::vector<Result> out;
    out.reserve(results.size());

    for (size_t i{}; i < results.size(); ++i)
    {
        // usearch's cosine distance is 1 - cosine similarity, so this recovers the similarity
        const float similarity = 1.0f - results[i].distance;

        // Unrelated or opposite meanings: leave the item out rather than return a zero score, which would
        // still count this ranker's weight against the item in the fusion
        if (similarity <= 0.0f) { continue; }

        const auto index = static_cast<size_t>(results[i].member.key);
        out.push_back(Result{(*m_files)[index], std::min(similarity, 1.0f)});
    }

    std::sort(out.begin(), out.end(), [](const Result& a, const Result& b) { return a.m_score > b.m_score; });

    return out;
}
