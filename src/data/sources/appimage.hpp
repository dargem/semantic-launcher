#pragma once

#include "src/data/sources/i_aggregate.hpp"
#include <QDateTime>
#include <QString>
#include <filesystem>
#include <optional>
#include <unordered_map>
#include <vector>

// Aggregates AppImages from configs::APPIMAGE_DIRS
class AppImage : public IAggregate
{
public:
    AppImage();
    bool check_applicable() const override;
    void aggregate(siv::Vector<File>& files, std::unordered_map<std::string, siv::ID>& membership) const override;
    std::string_view name() const override { return "AppImages"; }

    ~AppImage() override = default;

private:
    struct CachedEntry
    {
        QDateTime m_modified;
        std::optional<File> m_file; // nullopt if the embedded .desktop entry hides the app
    };

    // Runs the AppImage to extract its .desktop entry, falling back to a generic entry
    static std::optional<File> load_appimage(const QString& appimage_path);

    struct SearchDir
    {
        std::filesystem::path m_path;
        bool m_recursive;
    };
    std::vector<SearchDir> m_dirs;

    // Extracting means running each AppImage, so results are kept across re-aggregations (keyed by path,
    // invalidated by modification time). aggregate() never runs concurrently with itself, hence no lock.
    mutable std::unordered_map<std::string, CachedEntry> m_cache;
};
