#pragma once

#include "src/data/sources/appimage.hpp"
#include "src/data/sources/application.hpp"
#include "src/data/sources/i_aggregate.hpp"
#include "src/data/sources/pacman.hpp"
#include "src/data/sources/path.hpp"
#include <QCoreApplication>
#include <QStandardPaths>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Config file, can move to json later if necessary

// What aggregators the program will try to aggregate files from
// There is a detection system inplace additionally also
// e.g. if pacman cannot be found for example it will be skipped

namespace configs
{

// The embedding model to use, located in the models/ directory
inline static const std::string MODEL_NAME = "model.gguf";

inline std::string resolve_model_path(const std::string& name = MODEL_NAME)
{
    if (const char* env = std::getenv("SEMANTIC_LAUNCHER_MODEL_PATH"))
    {
        if (std::filesystem::exists(env)) return env;
    }

    std::vector<std::filesystem::path> search_dirs = {
        std::filesystem::current_path() / "models",
        std::filesystem::current_path(),
    };

    // Check directory relative to the running binary (e.g. build dir or install prefix)
    QString app_dir = QCoreApplication::applicationDirPath();
    if (!app_dir.isEmpty())
    {
        std::filesystem::path bin_dir = app_dir.toStdString();
        search_dirs.push_back(bin_dir / "models");
        search_dirs.push_back(bin_dir / ".." / "models");
        search_dirs.push_back(bin_dir / ".." / "share" / "semantic-launcher" / "models");
    }

    // Standard system & user data locations (e.g. ~/.local/share/semantic-launcher/models,
    // /usr/share/semantic-launcher/models)
    for (const auto& loc : QStandardPaths::standardLocations(QStandardPaths::AppDataLocation))
    {
        search_dirs.push_back(std::filesystem::path(loc.toStdString()) / "models");
        search_dirs.push_back(std::filesystem::path(loc.toStdString()));
    }

    search_dirs.push_back(std::filesystem::path("/usr/local/share/semantic-launcher/models"));
    search_dirs.push_back(std::filesystem::path("/usr/share/semantic-launcher/models"));

    for (const auto& dir : search_dirs)
    {
        std::error_code ec;
        auto path = dir / name;
        if (std::filesystem::exists(path, ec)) return path.lexically_normal().string();
    }
    return "models/" + name;
}

// Startup defaults for the settings panel; rankers and aggregators can be toggled at runtime from the GUI.

enum class RankerKind
{
    FUZZY_NAME,
    SEMANTIC,
    FUZZY_DESC,
};

enum class AggregatorKind
{
    APPLICATION,
    APPIMAGE,
    PACMAN,
    PATH,
};

struct RankerSetting
{
    RankerKind m_kind;
    double m_weight; // CombSUM weight, used while the ranker is enabled
    bool m_enabled;
};

struct AggregatorSetting
{
    AggregatorKind m_kind;
    bool m_enabled; // Aggregators additionally self-check check_applicable()
};

// CombSUM weights for rankers
inline constexpr double FUZZY_WEIGHT = 0.6;
inline constexpr double SEMANTIC_WEIGHT = 0.8;

// Order here is the order rankers appear in the settings panel and score breakdown
inline const std::vector<RankerSetting> DEFAULT_RANKERS = {
    {.m_kind = RankerKind::FUZZY_NAME, .m_weight = FUZZY_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::SEMANTIC, .m_weight = SEMANTIC_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::FUZZY_DESC, .m_weight = FUZZY_WEIGHT, .m_enabled = true},
};

// Order matters: later aggregators can overwrite entries found by earlier ones (e.g. .desktop files win)
inline const std::vector<AggregatorSetting> DEFAULT_AGGREGATORS = {
    {.m_kind = AggregatorKind::PACMAN, .m_enabled = false},
    {.m_kind = AggregatorKind::PATH, .m_enabled = false},
    {.m_kind = AggregatorKind::APPLICATION, .m_enabled = true},
    {.m_kind = AggregatorKind::APPIMAGE, .m_enabled = true},
};

inline std::unique_ptr<IAggregate> make_aggregator(AggregatorKind kind)
{
    switch (kind)
    {
    case AggregatorKind::APPLICATION: return std::make_unique<Application>();
    case AggregatorKind::APPIMAGE: return std::make_unique<AppImage>();
    case AggregatorKind::PACMAN: return std::make_unique<Pacman>();
    case AggregatorKind::PATH: return std::make_unique<Path>();
    }
    return nullptr;
}

struct AppImageDir
{
    std::string m_path; // Relative to $HOME, "" is $HOME itself
    bool m_recursive;
};

// Folders searched for AppImages. Each AppImage found is run with --appimage-extract to read its .desktop
// entry, so only list folders where you keep apps you trust (e.g. not ~/Downloads).
inline const std::vector<AppImageDir> APPIMAGE_DIRS = {
    {.m_path = "", .m_recursive = false},
    {.m_path = "Applications", .m_recursive = true},
    {.m_path = "AppImages", .m_recursive = true},
    {.m_path = ".local/bin", .m_recursive = false},
};

struct TerminalSetting
{
    std::string m_name;               // Executable name, looked up in $PATH
    std::vector<std::string> m_flags; // Arguments placed before the command to run, which is appended as separate args
};

// The terminals to check for on startup, if your terminal is not here it will not "see" it
// Earlier on the list == higher preference, if an undesired terminal is being used reorder it,
// or just delete the one you don't want
inline const std::vector<TerminalSetting> TERMINALS = {
    {.m_name = "kitty", .m_flags = {}},
    {.m_name = "alacritty", .m_flags = {"-e"}},
    {.m_name = "wezterm", .m_flags = {"start", "--"}},
    {.m_name = "konsole", .m_flags = {"-e"}},
    {.m_name = "gnome-terminal", .m_flags = {"--"}},
    {.m_name = "xfce4-terminal", .m_flags = {"-x"}},
    {.m_name = "foot", .m_flags = {}},
    {.m_name = "xterm", .m_flags = {"-e"}},
};

// The fuzzy match will use an exact match small strings (smaller than cutoff)
inline constexpr size_t EXACT_MATCH_SIZE_CUTOFF = 2;

} // namespace configs