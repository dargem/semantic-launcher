#pragma once

#include "src/data/result.hpp"
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

// Abstract aggregator
class IAggregate
{
public:
    // Validity check on whether this aggregation check should be used, i.e. pacman aggregator should check this system
    // is actually using pacman as its package manager
    virtual bool check_applicable() const = 0;

    // Take files and and a membership set, adds stuff it aggregates to files (checking for duplicates with membership)
    virtual void aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const = 0;

    // Human readable name, shown in the settings panel
    virtual std::string_view name() const = 0;

    virtual ~IAggregate() = default;

protected:
    static std::vector<std::string> search_terms(const File& file)
    {
        std::vector<std::string> terms;
        if (!file.m_name.empty()) terms.push_back(file.m_name);
        if (!file.m_executable.empty())
        {
            // Some apps have the same executable (e.g. steam) with "specification" via args
            // So to stop improper collisions we concat filename with arguments
            // Linux filenames and arguments can't contain a null terminator, so it's a safe separator
            std::string term = file.m_executable.filename();
            term += '\0';
            for (const auto& arg : file.m_args)
            {
                term += arg;
                term += '\0';
            }
            terms.push_back(term);
        }
        return terms;
    }

    static std::optional<size_t> find_membership(const std::unordered_map<std::string, size_t>& membership,
                                                 const File& file)
    {
        for (const auto& term : search_terms(file))
        {
            if (auto it = membership.find(term); it != membership.end()) { return it->second; }
        }
        return std::nullopt;
    }

    // Appends a file and returns its index
    static size_t add_file(std::vector<File>& files, const File& file)
    {
        files.push_back(file);
        return files.size() - 1;
    }

    // Assumes the file you are registering is NOT a member already
    static void register_membership(std::unordered_map<std::string, size_t>& membership, const File& file, size_t id)
    {
        for (const auto& term : search_terms(file)) { membership[term] = id; }
    }
};