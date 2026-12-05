#include "src/data/sources/application.hpp"
#include "src/data/result.hpp"
#include "src/utils/desktop_utils.hpp"
#include "src/utils/steam_metadata.hpp"
#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>
#include <QString>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

Application::Application()
{
    for (const auto& dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
    {
        m_desktop_folders.push_back(dir.toStdString());
    }
}

bool Application::check_applicable() const
{
    return std::ranges::any_of(m_desktop_folders,
                               [](const std::filesystem::path& path)
                               { return QDir(QString::fromStdString(path.string())).exists(); });
}

void Application::aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const
{
    // Desktop file IDs already seen. Folders are ordered by precedence (user before system), and the first file
    // with a given ID wins even if it isn't listed: that's how a user override hides or replaces a system entry.
    std::unordered_set<std::string> seen_ids;
    SteamMetadata steam; // Only reads Steam's files if a Steam game turns up
    std::vector<File> entries;

    for (const auto& folder : m_desktop_folders)
    {
        const QDir dir(QString::fromStdString(folder.string()));
        if (!dir.exists()) { continue; }

        QDirIterator it(dir.path(), {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            const QFileInfo desktop_file = it.nextFileInfo();

            // The ID is the path relative to the applications folder with '/' replaced by '-'
            const std::string id = dir.relativeFilePath(desktop_file.filePath()).replace('/', '-').toStdString();
            if (!seen_ids.insert(id).second) { continue; }

            auto entry_opt = DesktopUtils::load_entry(desktop_file);
            if (!entry_opt) { continue; }
            steam.enrich(*entry_opt);
            entries.push_back(std::move(*entry_opt));
        }
    }

    // An entry can only stand for its executable if no other entry runs it too (unlike steam or flatpak)
    std::vector<std::optional<std::filesystem::path>> resolved;
    std::unordered_map<std::string, size_t> executable_uses;
    for (const auto& entry : entries)
    {
        resolved.push_back(resolve_executable(entry.m_executable));
        if (resolved.back()) { ++executable_uses[resolved.back()->string()]; }
    }

    for (size_t i = 0; i < entries.size(); ++i)
    {
        const File& entry = entries[i];
        const bool sole_entry = resolved[i] && executable_uses[resolved[i]->string()] == 1;

        std::optional<size_t> match = find_membership(membership, entry);
        if (!match && sole_entry)
        {
            // A bare command for the same program, e.g. "vlc" for VLC media player's "vlc --started-from-file"
            if (auto it = membership.find(command_key(*resolved[i]));
                it != membership.end() && files[it->second].m_command_line)
            {
                match = it->second;
            }
        }

        // Desktop entries are high priority, so they overwrite what they match
        const size_t file_id = match ? *match : add_file(files, entry);
        if (match)
        {
            // A replaced command's name ("vlc" for VLC media player) is what a terminal user would type for it
            const File& replaced = files[file_id];
            std::string command = replaced.m_command_line && replaced.m_name != entry.m_name ? replaced.m_name : "";
            files[file_id] = entry;
            if (!command.empty()) { files[file_id].m_keywords.push_back(std::move(command)); }
        }
        register_membership(membership, entry, file_id);
        if (sole_entry) { membership[app_entry_key(*resolved[i])] = file_id; }
    }
}
