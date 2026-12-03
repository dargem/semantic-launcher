#pragma once

#include "src/data/sources/i_aggregate.hpp"

// Aggregates executables found in the directories listed in $PATH, with descriptions from whatis
class Path : public IAggregate
{
public:
    bool check_applicable() const override;

    void aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const override;

    std::string_view name() const override { return "$PATH executables"; }

    ~Path() override = default;
};
