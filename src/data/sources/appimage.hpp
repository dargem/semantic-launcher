#pragma once

#include "src/data/sources/i_aggregate.hpp"

class AppImage : public IAggregate
{
public:
    bool check_applicable() const override;
    void aggregate(siv::Vector<File>& files, std::unordered_map<std::string, siv::ID>& membership) const override;
    std::string_view name() const override { return "AppImages"; }

    ~AppImage() = default;

private:
};