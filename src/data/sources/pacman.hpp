#pragma once

#include "src/data/sources/i_aggregate.hpp"

// Aggregates from pacman
class Pacman : public IAggregate
{
public:
    bool check_applicable() const override;

    void aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const override;

    std::string_view name() const override { return "Pacman packages"; }

    ~Pacman() override = default;
};