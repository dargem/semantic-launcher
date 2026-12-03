#include "src/data/sources/path.hpp"
#include "src/data/result.hpp"

#include <QProcess>
#include <QStandardPaths>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <unordered_set>
#include <vector>

namespace
{

std::vector<std::filesystem::path> path_dirs()
{
    std::vector<std::filesystem::path> dirs;
    const char* env = std::getenv("PATH");
    if (!env) return dirs;

    std::unordered_set<std::string> seen;
    std::string_view rest{env};
    while (!rest.empty())
    {
        size_t sep = rest.find(':');
        std::string_view entry = rest.substr(0, sep);
        rest = sep == std::string_view::npos ? std::string_view{} : rest.substr(sep + 1);
        if (entry.empty()) continue; // An empty entry means the cwd, which is meaningless for a launcher

        std::error_code ec;
        std::filesystem::path dir = std::filesystem::canonical(std::filesystem::path(entry), ec);
        if (ec || !std::filesystem::is_directory(dir, ec)) continue;
        if (seen.insert(dir.string()).second) dirs.push_back(dir);
    }
    return dirs;
}

// Lower is better: prefer user commands, then admin commands, then games, then anything else
int section_rank(const QString& section)
{
    if (section.startsWith('1')) return 0;
    if (section.startsWith('8')) return 1;
    if (section.startsWith('6')) return 2;
    return 3;
}

// Batch lookup of man page summaries, returns name -> description for names whatis knows about
std::unordered_map<std::string, std::string> whatis_descriptions(const QStringList& names)
{
    std::unordered_map<std::string, std::string> descriptions;
    if (names.isEmpty() || QStandardPaths::findExecutable("whatis").isEmpty()) return descriptions;

    QProcess whatis;
    whatis.setProcessChannelMode(QProcess::SeparateChannels); // "nothing appropriate" lines go to stderr
    whatis.start("whatis", names);
    if (!whatis.waitForFinished(30000))
    {
        whatis.kill();
        whatis.waitForFinished();
    }

    // Lines look like: "ls (1)               - list directory contents"
    std::unordered_map<std::string, int> best_rank;
    const QStringList lines = QString::fromUtf8(whatis.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        qsizetype open = line.indexOf(" (");
        qsizetype close = line.indexOf(')', open);
        qsizetype dash = line.indexOf(" - ", close);
        if (open <= 0 || close < 0 || dash < 0) continue;

        std::string name = line.left(open).trimmed().toStdString();
        QString section = line.mid(open + 2, close - open - 2);
        std::string description = line.mid(dash + 3).trimmed().toStdString();
        if (description.empty()) continue;

        int rank = section_rank(section);
        if (auto it = best_rank.find(name); it != best_rank.end() && it->second <= rank) continue;
        best_rank[name] = rank;
        descriptions[name] = std::move(description);
    }
    return descriptions;
}

} // namespace

bool Path::check_applicable() const { return !path_dirs().empty(); }

void Path::aggregate(siv::Vector<File>& files, std::unordered_map<std::string, siv::ID>& membership) const
{
    // Earlier $PATH directories shadow later ones, same as the shell's lookup
    std::vector<File> found;
    std::unordered_set<std::string> seen_names;
    QStringList names;

    for (const auto& dir : path_dirs())
    {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            std::error_code entry_ec;
            if (!entry.is_regular_file(entry_ec)) continue; // follows symlinks
            std::string name = entry.path().filename().string();
            if (name.empty() || name.front() == '.' || seen_names.contains(name)) continue;
            if (::access(entry.path().c_str(), X_OK) != 0) continue;

            seen_names.insert(name);
            names.push_back(QString::fromStdString(name));
            found.push_back(File{.m_name = name, .m_executable = entry.path(), .m_launch_type = LaunchType::TERMINAL});
        }
    }

    auto descriptions = whatis_descriptions(names);

    for (auto& file : found)
    {
        if (auto it = descriptions.find(file.m_name); it != descriptions.end()) file.m_description = it->second;

        if (auto match = find_membership(membership, file))
        {
            // Already known (e.g. from pacman), only fill in a missing description
            siv::ID id = *match;
            File& existing = files[id];
            if (existing.m_description.empty() && !file.m_description.empty())
            {
                existing.m_description = file.m_description;
            }
            register_membership(membership, existing, id);
        }
        else
        {
            siv::ID id = files.push_back(file);
            register_membership(membership, file, id);
        }
    }
}
