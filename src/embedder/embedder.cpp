#include "src/embedder/embedder.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>
#include <stdexcept>

Embedder::Embedder(const std::string& model_path)
{
    if (!std::filesystem::exists(model_path))
    {
        throw std::runtime_error("Embedding model file not found: " + model_path +
                                 "\nPlease ensure model.gguf exists in ~/.local/share/semantic-launcher/models/, "
                                 "/usr/share/semantic-launcher/models/, or set SEMANTIC_LAUNCHER_MODEL_PATH.");
    }

    llama_backend_init();

    llama_model_params mparams = llama_model_default_params();
    m_model.reset(llama_model_load_from_file(model_path.c_str(), mparams));
    if (!m_model) { throw std::runtime_error("Failed to load llama model from: " + model_path); }

    auto make_context = [&](enum llama_pooling_type pooling)
    {
        llama_context_params cparams = llama_context_default_params();
        cparams.embeddings = true;
        cparams.pooling_type = pooling;
        cparams.n_ubatch = cparams.n_batch = 512;
        m_ctx.reset(llama_init_from_model(m_model.get(), cparams));
        if (!m_ctx) { throw std::runtime_error("Failed to initialize llama context from model: " + model_path); }
    };

    // Use the pooling the model declares; models without that metadata fall back to CLS pooling
    make_context(LLAMA_POOLING_TYPE_UNSPECIFIED);
    if (llama_pooling_type(m_ctx.get()) == LLAMA_POOLING_TYPE_NONE) { make_context(LLAMA_POOLING_TYPE_CLS); }
}

int Embedder::get_dimensionality() const { return llama_model_n_embd(m_model.get()); }

std::vector<float> Embedder::embed(std::string_view text) const
{
    const llama_vocab* vocab = llama_model_get_vocab(m_model.get());

    std::vector<llama_token> tokens(text.size() + 8);
    int n = llama_tokenize(
        vocab, text.data(), static_cast<int32_t>(text.size()), tokens.data(), tokens.size(), true, false);
    if (n < 0)
    {
        // Buffer was too small, -n is the required size
        tokens.resize(static_cast<size_t>(-n));
        n = llama_tokenize(
            vocab, text.data(), static_cast<int32_t>(text.size()), tokens.data(), tokens.size(), true, false);
    }
    if (n <= 0) { return {}; }

    // Non-causal encoding can't be split into micro-batches, llama.cpp aborts if a batch exceeds n_ubatch
    tokens.resize(std::min(static_cast<size_t>(n), static_cast<size_t>(llama_n_ubatch(m_ctx.get()))));

    // Encoder-only models (BERT etc.) have no memory and are run with encode. Decoder-based embedding models
    // need decode, with the memory cleared first since embeddings keep no useful state between calls.
    llama_batch batch = llama_batch_get_one(tokens.data(), static_cast<int32_t>(tokens.size()));
    int status = 0;
    if (llama_memory_t memory = llama_get_memory(m_ctx.get()))
    {
        llama_memory_clear(memory, true);
        status = llama_decode(m_ctx.get(), batch);
    }
    else
    {
        status = llama_encode(m_ctx.get(), batch);
    }
    if (status < 0) { return {}; }

    const float* emb = llama_get_embeddings_seq(m_ctx.get(), 0);
    if (!emb) { return {}; }

    std::vector<float> result(emb, emb + get_dimensionality());

    // normalize for cosine similarity
    const float norm = std::sqrt(std::inner_product(result.begin(), result.end(), result.begin(), 0.0f));
    if (norm > 0.0f)
    {
        for (auto& v : result) v /= norm;
    }
    return result;
}
