#include "src/ranker/semantic_ranker.hpp"
#include "src/configs.hpp"
#include "src/utils/text_utils.hpp"

#include <algorithm>
#include <array>

namespace
{
// Embeddings are normalized, so their dot product is the cosine similarity. Eight separate sums let the compiler
// vectorize the loop without -ffast-math (a single running sum has to be added up in order).
float dot(const float* a, const float* b, size_t dim)
{
    std::array<float, 8> sums{};
    size_t d = 0;
    for (; d + sums.size() <= dim; d += sums.size())
    {
        for (size_t lane = 0; lane < sums.size(); ++lane) { sums[lane] += a[d + lane] * b[d + lane]; }
    }
    float total = 0.0f;
    for (; d < dim; ++d) { total += a[d] * b[d]; }
    for (const float sum : sums) { total += sum; }
    return total;
}
} // namespace

SemanticRanker::SemanticRanker(Embedder embedder)
    : m_embedder(std::move(embedder)), m_dimensions(static_cast<size_t>(m_embedder.get_dimensionality()))
{
}

void SemanticRanker::build_index(const std::vector<File>& files)
{
    m_vectors.clear();
    m_ids.clear();

    for (size_t i{}; i < files.size(); ++i)
    {
        const File& file = files[i];

        // An app entry with no description falls back to its name, which still says something for names like
        // "Disk Usage Analyzer". Bare commands don't: names like "btfdiff" only make noise in the results.
        const std::string& text = file.m_description.empty() && !file.m_command_line ? file.m_name : file.m_description;
        if (text.empty()) { continue; }

        auto it = m_embedding_cache.find(text);
        if (it == m_embedding_cache.end()) { it = m_embedding_cache.emplace(text, m_embedder.embed(text)).first; }
        if (it->second.size() != m_dimensions) { continue; } // Embedding failed
        m_vectors.insert(m_vectors.end(), it->second.begin(), it->second.end());
        m_ids.push_back(i);
    }
}

std::vector<Match> SemanticRanker::get_best(std::string_view query, size_t n) const
{
    if (query.empty() || n == 0 || m_ids.empty()) { return {}; }
    // A letter or two carries no meaning to embed, and skipping it saves an embedding per early keystroke
    if (text_utils::trimmed_length(query) <= configs::SHORT_QUERY_LENGTH) { return {}; }

    const auto embedding = m_embedder.embed(query);
    if (embedding.size() != m_dimensions) { return {}; }

    // Exact search: with a few thousand vectors at most, scanning them all is faster than an approximate index
    // (and building one), and never misses a match
    std::vector<Match> out;
    for (size_t row = 0; row < m_ids.size(); ++row)
    {
        const double similarity = dot(m_vectors.data() + row * m_dimensions, embedding.data(), m_dimensions);
        const double score = (similarity - configs::SEMANTIC_SIMILARITY_FLOOR) /
                             (configs::SEMANTIC_SIMILARITY_CEILING - configs::SEMANTIC_SIMILARITY_FLOOR);

        // At or below the floor: leave the item out rather than return a zero score, which would still count
        // this ranker's weight against the item in the fusion
        if (score <= 0.0) { continue; }

        out.push_back({.m_id = m_ids[row], .m_score = static_cast<float>(std::min(score, 1.0))});
    }

    const auto by_score = [](const Match& a, const Match& b) { return a.m_score > b.m_score; };
    const size_t count = std::min(n, out.size());
    std::partial_sort(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(count), out.end(), by_score);
    out.resize(count);

    return out;
}
