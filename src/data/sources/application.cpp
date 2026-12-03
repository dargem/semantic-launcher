#include "src/data/sources/application.hpp"
#include "src/data/result.hpp"
#include "src/utils/desktop_utils.hpp"
#include "src/utils/index_vector.hpp"
#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>
#include <QString>
#include <algorithm>
#include <unordered_set>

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

void Application::aggregate(siv::Vector<File>& files, std::unordered_map<std::string, siv::ID>& membership) const
{
    // Desktop file IDs already seen. Folders are ordered by precedence (user before system), and the first file
    // with a given ID wins even if it isn't listed: that's how a user override hides or replaces a system entry.
    std::unordered_set<std::string> seen_ids;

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
            const File& entry = *entry_opt;

            if (auto match = find_membership(membership, entry))
            {
                // We will do an overwrite as desktop is high priority
                siv::ID file_id = *match;
                files[file_id] = entry;
                register_membership(membership, entry, file_id);
                continue;
            }

            // Make a new entry else-wise
            siv::ID file_id = files.push_back(entry);
            register_membership(membership, entry, file_id);
        }
    }
}
