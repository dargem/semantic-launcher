#pragma once

#include "src/data/sources/i_aggregate.hpp"
#include <filesystem>
#include <unordered_map>
#include <vector>

// Aggregates from .desktop files
class Application : public IAggregate
{
public:
    Application();
    bool check_applicable() const override;
    void aggregate(siv::Vector<File>& files, std::unordered_map<std::string, siv::ID>& membership) const override;
    std::string_view name() const override { return "Desktop entries"; }
    ~Application() override = default;

private:
    std::vector<std::filesystem::path> m_desktop_folders; // .desktop folders, highest precedence first
};
