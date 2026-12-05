#pragma once

#include "src/ranker/i_ranker.hpp"
#include <string>
#include <string_view>
#include <vector>

// Base for rankers that match query words against a set of words per file (exact, prefix or typo). Each query word
// is weighted by how rare it is among the files, so a common word like "file" scores lower than a distinctive one
// like "torrent". Word scores combine as a noisy-OR, so one strong word is enough and extra matching words add with
// diminishing returns, staying within [0, 1]. Subclasses choose which words of a file and of the query are used.
class WordRanker : public IRanker
{
public:
    void build_index(const std::vector<File>& files) final;

    std::vector<Match> get_best(std::string_view query, size_t n) const final;

protected:
    // The file's words to match against, lowercased (see fuzzy_match::split_words)
    virtual std::vector<std::string> words_of(const File& file) const = 0;

    // Whether a lowercased query word takes part in matching
    virtual bool use_query_word(std::string_view word) const = 0;

    // Whether a query word can match a file word with a typo
    virtual bool allow_typos() const { return true; }

    // Whether a file's score is scaled by the share of query words it matched. Off, a query word the file doesn't
    // match costs it nothing.
    virtual bool scale_by_coverage() const { return false; }

private:
    std::vector<std::vector<std::string>> m_words; // Per file, indexed by file id
    size_t m_nonempty_count{0};                    // Files with at least one word
};
