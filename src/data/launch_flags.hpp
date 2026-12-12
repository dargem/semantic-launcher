#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// The user's changes to an app's launch command, made from the result details and keyed by File::m_name: extra
// flags (stored as typed, shell-like quoting allowed) appended after the app's own arguments, and default arguments
// to leave out (e.g. an AppImage's --no-sandbox).
class LaunchFlags
{
public:
    // In memory only: nothing is loaded or saved
    LaunchFlags() = default;
    // Loads path if it exists, and saves after every change
    explicit LaunchFlags(std::filesystem::path path);

    // $XDG_CONFIG_HOME/hunch/flags.json
    static std::filesystem::path default_path();

    // The added flags as the user typed them, empty if none
    std::string get(const std::string& app) const;
    // Empty (or only whitespace) flags clear the added flags
    void set(const std::string& app, const std::string& flags);

    // Whether the default argument arg is left out of the app's launch command
    bool is_removed(const std::string& app, const std::string& arg) const;
    void set_removed(const std::string& app, const std::string& arg, bool removed);

    // args (the app's own) without the removed ones, followed by the added flags split into arguments
    std::vector<std::string> apply(const std::string& app, const std::vector<std::string>& args) const;

private:
    struct Changes
    {
        std::string m_added;
        std::vector<std::string> m_removed;
        bool empty() const { return m_added.empty() && m_removed.empty(); }
    };

    const Changes* find(const std::string& app) const;
    // Drops the app's entry once it changes nothing, then saves
    void changed(const std::string& app);
    void load();
    void save() const;

    std::optional<std::filesystem::path> m_path;
    std::unordered_map<std::string, Changes> m_apps;
};
