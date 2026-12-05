#pragma once

#include "src/data/result.hpp"
#include <QByteArray>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Fills in descriptions for Steam games from the Steam client's local caches. No network access:
// - userdata/<account>/config/librarycache/<appid>.json: the store page's short description ("snippet"), only
//   cached once the game's page has been opened in the library
// - appcache/appinfo.vdf: store tags (by id, most voted first) for every owned app
// - userdata/<account>/config/localconfig.vdf: the tag id -> name table, and each game's playtime and last played
// Files are read lazily on the first Steam entry, so construct one per aggregation run to pick up changes.
class SteamMetadata
{
public:
    // If file launches a Steam game (steam://rungameid/<appid>), replaces its description with
    // "<snippet> Tags: <tags>" and adds the top tags to its keywords. Falls back to the existing description when
    // there is no snippet, and leaves the file alone when Steam has nothing for the game. Also fills in the game's
    // playtime and when it was last played.
    void enrich(File& file);

private:
    void load();
    std::string snippet(uint32_t appid) const;

    struct AppInfo
    {
        std::vector<std::string> m_tags;  // Store tag names, most voted first
        std::optional<uint32_t> m_parent; // The full game, for demos
    };
    AppInfo app_info(uint32_t appid) const;

    bool m_loaded{false};
    std::optional<std::filesystem::path> m_root;           // Steam install dir
    std::vector<std::filesystem::path> m_user_dirs;        // userdata/<account>, most recently used first
    std::unordered_map<uint32_t, std::string> m_tag_names; // tag id -> name

    struct Usage
    {
        uint32_t m_playtime_minutes{0};
        int64_t m_last_played{0};
    };
    std::unordered_map<uint32_t, Usage> m_usage; // appid -> the most recent account's use of it

    // appinfo.vdf, kept in memory; records are only parsed when looked up
    QByteArray m_appinfo;
    uint32_t m_appinfo_version{0};
    std::vector<std::string> m_appinfo_strings;                       // v29+ key string table
    std::unordered_map<uint32_t, std::string_view> m_appinfo_records; // appid -> binary key values
};
