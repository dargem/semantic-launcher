#include "src/data/sources/application.hpp"
#include "src/data/result.hpp"
#include "src/utils/desktop_utils.hpp"
#include "src/utils/steam_metadata.hpp"
#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>
#include <QString>
#include <algorithm>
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
            const File& entry = *entry_opt;

            if (auto match = find_membership(membership, entry))
            {
                // We will do an overwrite as desktop is high priority
                size_t file_id = *match;
                files[file_id] = entry;
                register_membership(membership, entry, file_id);
                continue;
            }

            // Make a new entry else-wise
            size_t file_id = add_file(files, entry);
            register_membership(membership, entry, file_id);
        }
    }
}
