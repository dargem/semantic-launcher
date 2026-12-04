#include "src/data/sources/pacman.hpp"
#include "src/data/result.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <unordered_set>
#include <vector>

namespace
{
// pacman translates its -Qi field labels (German prints "Beschreibung", not "Description"), so it's run untranslated
QProcessEnvironment untranslated_environment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    env.remove("LANGUAGE"); // gettext lets it override LC_ALL unless the locale counts as C
    return env;
}
} // namespace

// Check if pacman is available
bool Pacman::check_applicable() const
{
    QString pacman = QStandardPaths::findExecutable("pacman");
    return !pacman.isEmpty();
}

void Pacman::aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const
{
    // One call lists the files of every explicitly installed package, one "<package> <path>" per line
    const QProcessEnvironment env = untranslated_environment();

    QProcess list_files;
    list_files.setProcessEnvironment(env);
    list_files.start("pacman", {"-Qle"});
    list_files.waitForFinished();
    const QStringList lines = QString::fromUtf8(list_files.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);

    struct TempFile
    {
        std::string m_pkg_name;
        File m_file;
    };

    // Shared libraries under /opt are often marked executable but aren't programs
    static const QRegularExpression SHARED_LIBRARY(R"(\.so(\.\d+)*$)");

    // Keep the packages' executables
    std::vector<TempFile> temp_files;
    for (const QString& line : lines)
    {
        const qsizetype space = line.indexOf(' ');
        if (space <= 0) continue;
        const QString path = line.mid(space + 1);
        if (path.endsWith('/')) continue; // Directory
        if (!path.startsWith("/usr/bin/") && !path.startsWith("/usr/local/bin/") && !path.startsWith("/opt/")) continue;

        const QFileInfo file_info(path);
        if (file_info.isFile() && file_info.isExecutable() && !SHARED_LIBRARY.match(file_info.fileName()).hasMatch())
        {
            temp_files.push_back(
                TempFile{line.left(space).toStdString(),
                         File{.m_name = file_info.fileName().toStdString(), .m_executable = path.toStdString()}});
        }
    }

    // pacman -Qi with no package names would describe every installed package
    if (temp_files.empty()) { return; }

    // We have files but for each need to fill in description and add them
    QProcess get_info;
    get_info.setProcessEnvironment(env);
    QStringList args = {"-Qi"};
    QStringList unique_pkg_names;
    std::unordered_set<std::string> unique_pkgs;
    for (auto& temp : temp_files)
    {
        if (!unique_pkgs.contains(temp.m_pkg_name))
        {
            unique_pkgs.insert(temp.m_pkg_name);
            unique_pkg_names += QString::fromStdString(temp.m_pkg_name);
        }
    }

    args += unique_pkg_names;
    get_info.start("pacman", args);
    get_info.waitForFinished();
    QString info_blob = get_info.readAllStandardOutput();

    // Parse the info_blob into a map of package_name -> description
    std::unordered_map<std::string, std::string> pkg_descriptions;
    const QStringList blocks = info_blob.split("\n\n", Qt::SkipEmptyParts);
    for (const QString& block : blocks)
    {
        QString name, description;
        for (const QString& line : block.split('\n'))
        {
            if (line.startsWith("Name")) { name = line.section(':', 1).trimmed(); }
            else if (line.startsWith("Description")) { description = line.section(':', 1).trimmed(); }
        }
        if (!name.isEmpty()) { pkg_descriptions[name.toStdString()] = description.toStdString(); }
    }

    // Now assign descriptions and add to files
    for (auto& temp : temp_files)
    {
        if (pkg_descriptions.contains(temp.m_pkg_name))
        {
            temp.m_file.m_description = pkg_descriptions[temp.m_pkg_name];
        }

        if (auto match = find_membership(membership, temp.m_file))
        {
            size_t id = *match;
            File& file = files[id];
            if (file.m_description.empty() && !temp.m_file.m_description.empty())
            {
                file.m_description = temp.m_file.m_description;
            }
            register_membership(membership, file, id);
        }
        else
        {
            temp.m_file.m_launch_type = LaunchType::TERMINAL;
            size_t id = add_file(files, temp.m_file);
            register_membership(membership, temp.m_file, id);
        }
    }
}