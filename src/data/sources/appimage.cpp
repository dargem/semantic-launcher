#include "src/data/sources/appimage.hpp"
#include "src/configs.hpp"
#include "src/utils/desktop_utils.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <optional>

AppImage::AppImage()
{
    const std::filesystem::path home = QDir::homePath().toStdString();
    for (const auto& dir : configs::APPIMAGE_DIRS)
    {
        m_dirs.push_back({.m_path = dir.m_path.empty() ? home : home / dir.m_path, .m_recursive = dir.m_recursive});
    }
}

bool AppImage::check_applicable() const
{
    return std::ranges::any_of(m_dirs,
                               [](const SearchDir& dir)
                               {
                                   std::error_code ec;
                                   return std::filesystem::is_directory(dir.m_path, ec);
                               });
}

namespace
{
// Extracts the files matching pattern from the AppImage into working_dir/squashfs-root. Runs the AppImage.
void extract(const QString& appimage_path, const QString& pattern, const QString& working_dir)
{
    QProcess process;
    process.setWorkingDirectory(working_dir);
    process.start(appimage_path, {"--appimage-extract", pattern});
    if (!process.waitForFinished(3000)) // 3 seconds timeout
    {
        process.kill();
        process.waitForFinished();
    }
}

// Extracts the AppImage's own icon (.DirIcon) into the cache, since it usually isn't in any icon theme.
// Returns the cached file's path.
std::optional<std::filesystem::path> extract_icon(const QString& appimage_path, const QString& working_dir)
{
    const QDir root(working_dir + "/squashfs-root");
    extract(appimage_path, ".DirIcon", working_dir);

    // .DirIcon is normally a symlink into usr/share/icons, whose target has to be extracted separately
    const QFileInfo dir_icon(root.filePath(".DirIcon"));
    if (dir_icon.isSymLink())
    {
        const QString target = root.relativeFilePath(dir_icon.symLinkTarget());
        if (target.startsWith("..")) { return std::nullopt; } // Points outside the image
        extract(appimage_path, target, working_dir);
    }

    const QFileInfo icon(dir_icon.canonicalFilePath());
    if (icon.filePath().isEmpty() || !icon.isFile()) { return std::nullopt; }

    QString suffix = icon.suffix().toLower();
    if (suffix != "png" && suffix != "svg" && suffix != "xpm")
    {
        QFile file(icon.filePath());
        suffix = file.open(QIODevice::ReadOnly) && file.read(1024).contains("<svg") ? "svg" : "png";
    }

    const QString cache_dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/appimage-icons";
    if (!QDir().mkpath(cache_dir)) { return std::nullopt; }

    // The path hash keeps AppImages with the same file name in different folders apart
    const QString dest = QString("%1/%2-%3.%4")
                             .arg(cache_dir,
                                  QFileInfo(appimage_path).completeBaseName(),
                                  QString::number(qHash(appimage_path), 16),
                                  suffix);
    QFile::remove(dest);
    if (!QFile::copy(icon.filePath(), dest)) { return std::nullopt; }
    return dest.toStdString();
}
} // namespace

std::optional<File> AppImage::load_appimage(const QString& appimage_path)
{
    const QFileInfo appimage_info(appimage_path);
    const std::string fallback_name = appimage_info.completeBaseName().toStdString();

    File file{.m_name = fallback_name,
              .m_executable = appimage_path.toStdString(),
              .m_description = "AppImage Application",
              .m_launch_type = LaunchType::DIRECT};

    QTemporaryDir temp_dir;
    if (!temp_dir.isValid()) { return file; }

    extract(appimage_path, "*.desktop", temp_dir.path());
    QDirIterator it(temp_dir.path() + "/squashfs-root", {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
    if (it.hasNext())
    {
        // TryExec in an embedded entry refers to a path inside the image, so don't check it
        auto entry = DesktopUtils::load_entry(it.nextFileInfo(), false);
        if (!entry) { return std::nullopt; }

        file = std::move(*entry);
        file.m_executable = appimage_path.toStdString();
        if (file.m_name.empty()) { file.m_name = fallback_name; }
    }

    // The entry's Icon= is normally a theme name that only exists inside the image, unless it's an absolute path
    const bool has_icon_file = file.m_icon && file.m_icon->is_absolute() && std::filesystem::exists(*file.m_icon);
    if (!has_icon_file)
    {
        if (auto icon = extract_icon(appimage_path, temp_dir.path())) { file.m_icon = std::move(icon); }
    }
    return file;
}

void AppImage::aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const
{
    for (const auto& dir : m_dirs)
    {
        QDirIterator it(QString::fromStdString(dir.m_path.string()),
                        {"*.appimage"},
                        QDir::Files | QDir::Executable,
                        dir.m_recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
        while (it.hasNext())
        {
            const QFileInfo info = it.nextFileInfo();
            const QString path = info.absoluteFilePath();
            const std::string key = path.toStdString();

            auto cached = m_cache.find(key);
            if (cached == m_cache.end() || cached->second.m_modified != info.lastModified())
            {
                cached = m_cache.insert_or_assign(key, CachedEntry{info.lastModified(), load_appimage(path)}).first;
            }
            if (!cached->second.m_file) { continue; }
            const File& file = *cached->second.m_file;
            const auto resolved = resolve_executable(file.m_executable);

            // A .desktop entry that already launches this AppImage wins
            if (resolved)
            {
                if (auto it = membership.find(app_entry_key(*resolved)); it != membership.end())
                {
                    register_membership(membership, file, it->second);
                    continue;
                }
            }

            std::optional<size_t> match = find_membership(membership, file);
            if (!match && resolved)
            {
                // A bare command for it, e.g. a ~/.local/bin/discord symlink to the AppImage
                if (auto it = membership.find(command_key(*resolved)); it != membership.end()) { match = it->second; }
            }

            if (!match)
            {
                size_t id = add_file(files, file);
                register_membership(membership, file, id);
                continue;
            }
            // Replaces a bare command, but not an app entry of the same name
            if (files[*match].m_command_line) { files[*match] = file; }
            register_membership(membership, file, *match);
        }
    }
}
