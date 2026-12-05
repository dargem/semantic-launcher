#pragma once

#include "src/ranker/fuzzy_match.hpp"
#include "src/ranker/i_ranker.hpp"
#include <optional>
#include <vector>

// Matches the query against file names: letters in order (prefixes, word starts, abbreviations), falling back
// to typo tolerance when they aren't all found. Each name is also tried without punctuation ("R.E.P.O." as
// "REPO"), and against the executable's name ("code" for Visual Studio Code) at a discount.
class FuzzyRanker : public IRanker
{
public:
    FuzzyRanker() = default;
    ~FuzzyRanker() override = default;

    void build_index(const std::vector<File>& files) override;

    std::vector<Match> get_best(std::string_view query, size_t n) const override;

    std::string_view name() const override { return "Fuzzy (name)"; }

private:
    struct NameTargets
    {
        fuzzy_match::Target m_name;
        std::optional<fuzzy_match::Target> m_without_punctuation; // Only if it differs from the name
        std::optional<fuzzy_match::Target> m_executable;          // Only if the executable is the file's own (see .cpp)
    };

    std::vector<NameTargets> m_targets; // Indexed by file id
};
