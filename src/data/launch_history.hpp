#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// What the user launched, and what they had typed when they did. Counts decay with a half-life of
// configs::HISTORY_HALF_LIFE_DAYS, so old habits fade. Apps are keyed by File::m_name.
class LaunchHistory
{
public:
    // In memory only: nothing is loaded or saved (for --test)
    LaunchHistory() = default;
    // Loads path if it exists, and saves to it after every record()
    explicit LaunchHistory(std::filesystem::path path);

    // $XDG_STATE_HOME/semantic-launcher/history.json
    static std::filesystem::path default_path();

    // Lowercased, trimmed, with runs of whitespace collapsed to one space
    static std::string normalize(std::string_view query);

    static int64_t now();

    // Records a launch of app, picked from the results of query (which may be empty)
    void record(std::string_view query, const std::string& app, int64_t time = now());

    // How much app gets launched, in [0, 1]: 0.5 at configs::LAUNCH_COUNT_HALF_PRIOR decayed launches
    double launch_prior(const std::string& app, int64_t time = now()) const;

    struct Pick
    {
        std::string m_query; // Normalized
        std::string m_app;
        double m_count; // Decayed number of times app was picked for m_query
    };
    // Picks recorded for a normalized query, for queries it starts with, and for queries that start with it
    std::vector<Pick> related_picks(std::string_view normalized_query, int64_t time = now()) const;

private:
    struct Entry
    {
        double m_count{0.0}; // As of m_last
        int64_t m_last{0};   // Unix time
    };
    static double decayed(const Entry& entry, int64_t time);

    void load();
    void save() const;

    std::optional<std::filesystem::path> m_path;
    std::unordered_map<std::string, Entry> m_apps;
    // Ordered so queries starting with a given text are one range
    std::map<std::string, std::unordered_map<std::string, Entry>, std::less<>> m_queries;
};
