#pragma once

#include <llama.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class Embedder
{
public:
    explicit Embedder(const std::string& model_path);

    // Embeds text based on the Embedder's model. Outputted floats are normalized.
    // Text longer than the model's batch size is truncated. Returns an empty vector on failure.
    std::vector<float> embed(std::string_view text) const;

    // Get dimensionality of the embedder (is dependent on model)
    int get_dimensionality() const;

private:
    struct ModelDeleter
    {
        void operator()(llama_model* model) const { llama_model_free(model); }
    };
    struct ContextDeleter
    {
        void operator()(llama_context* ctx) const { llama_free(ctx); }
    };

    std::unique_ptr<llama_model, ModelDeleter> m_model;
    std::unique_ptr<llama_context, ContextDeleter> m_ctx;
};
