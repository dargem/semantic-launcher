#include "src/ranker/semantic_ranker.hpp"
#include "src/configs.hpp"
#include "src/utils/text_utils.hpp"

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
    m_vector_db.clear();
    m_vector_db.reserve(files.size());

    for (size_t i{}; i < files.size(); ++i)
    {
        const File& file = files[i];

        // An app entry with no description falls back to its name, which still says something for names like
        // "Disk Usage Analyzer". Bare commands don't: names like "btfdiff" only make noise in the results.
        const std::string& text = file.m_description.empty() && !file.m_command_line ? file.m_name : file.m_description;
        if (text.empty()) { continue; }

        auto it = m_embedding_cache.find(text);
        if (it == m_embedding_cache.end()) { it = m_embedding_cache.emplace(text, m_embedder.embed(text)).first; }
        if (it->second.empty()) { continue; } // Embedding failed
        m_vector_db.add(i, it->second.data());
    }
}

std::vector<Match> SemanticRanker::get_best(std::string_view query, size_t n) const
{
    if (query.empty() || n == 0 || m_vector_db.size() == 0) { return {}; }
    // A letter or two carries no meaning to embed, and skipping it saves an embedding per early keystroke
    if (text_utils::trimmed_length(query) <= configs::SHORT_QUERY_LENGTH) { return {}; }

    auto embedding = m_embedder.embed(query);
    if (embedding.empty()) { return {}; }
    auto results = m_vector_db.search(embedding.data(), n);

    std::vector<Match> out;
    out.reserve(results.size());

    for (size_t i{}; i < results.size(); ++i)
    {
        // usearch's cosine distance is 1 - cosine similarity, so this recovers the similarity
        const double similarity = 1.0 - static_cast<double>(results[i].distance);
        const double score = (similarity - configs::SEMANTIC_SIMILARITY_FLOOR) /
                             (configs::SEMANTIC_SIMILARITY_CEILING - configs::SEMANTIC_SIMILARITY_FLOOR);

        // At or below the floor: leave the item out rather than return a zero score, which would still count
        // this ranker's weight against the item in the fusion
        if (score <= 0.0) { continue; }

        out.push_back(
            {.m_id = static_cast<size_t>(results[i].member.key), .m_score = static_cast<float>(std::min(score, 1.0))});
    }

    std::sort(out.begin(), out.end(), [](const Match& a, const Match& b) { return a.m_score > b.m_score; });

    return out;
}
