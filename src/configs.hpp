#pragma once

#include "src/data/sources/appimage.hpp"
#include "src/data/sources/application.hpp"
#include "src/data/sources/i_aggregate.hpp"
#include "src/data/sources/pacman.hpp"
#include "src/data/sources/path.hpp"
#include <QCoreApplication>
#include <QStandardPaths>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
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
    KEYWORD,
    HISTORY,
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
    double m_weight; // Fusion weight, used while the ranker is enabled
    bool m_enabled;
};

struct AggregatorSetting
{
    AggregatorKind m_kind;
    bool m_enabled; // Aggregators additionally self-check check_applicable()
};

// Power-sum fusion: a result's score is sum(weight * score^FUSION_POWER) / sum(active weights), where a ranker that
// didn't return the result adds nothing. Unlike rank fusion this keeps each ranker's confidence, so a weak semantic
// guess can't outrank a near-exact name match. A power above 1 lets one confident ranker outweigh several lukewarm
// ones (1 is a plain weighted sum). Relies on ranker scores being comparable, so recheck it if the semantic
// floor/ceiling below change. Weights and power were tuned offline on labelled queries; results were flat for
// powers 1.5-3, semantic 0.5-1, keywords 1-2 and description 0-0.2.
inline constexpr double FUSION_POWER = 2.0;

// Fusion weights for rankers
inline constexpr double FUZZY_NAME_WEIGHT = 1.0;
inline constexpr double SEMANTIC_WEIGHT = 0.7;
inline constexpr double FUZZY_DESC_WEIGHT = 0.1; // Mostly redundant with the semantic and keyword rankers
inline constexpr double KEYWORD_WEIGHT = 1.5;
// What was picked for a query before. A pick's score is 0.75 after one launch, so this weight lets one pick beat a
// strong name match, which is the point: the user told us what the query means to them.
inline constexpr double HISTORY_WEIGHT = 2.0;

// Usage prior (see IRanker::prior): a matched file's fused score is multiplied by (1 + PRIOR_BOOST * prior) /
// (1 + PRIOR_BOOST), so a much used app rises over an equally good match without beating a clearly better one
inline constexpr double PRIOR_BOOST = 0.2;
inline constexpr double LAUNCH_COUNT_HALF_PRIOR = 3.0;          // Decayed launch count giving a prior of 0.5
inline constexpr double STEAM_PLAYTIME_HALF_PRIOR_HOURS = 20.0; // Steam playtime giving a prior of 0.5...
inline constexpr double STEAM_RECENCY_HALF_LIFE_DAYS = 90.0;    // ...falling to half that if long unplayed

// Launch history (src/data/launch_history.*)
inline constexpr double HISTORY_HALF_LIFE_DAYS = 30.0; // Launch counts halve after this long
inline constexpr size_t HISTORY_MAX_QUERIES = 500;     // (query, app) pairs kept; the least used are dropped

// Order here is the order rankers appear in the settings panel and score breakdown
inline const std::vector<RankerSetting> DEFAULT_RANKERS = {
    {.m_kind = RankerKind::FUZZY_NAME, .m_weight = FUZZY_NAME_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::SEMANTIC, .m_weight = SEMANTIC_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::FUZZY_DESC, .m_weight = FUZZY_DESC_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::KEYWORD, .m_weight = KEYWORD_WEIGHT, .m_enabled = true},
    {.m_kind = RankerKind::HISTORY, .m_weight = HISTORY_WEIGHT, .m_enabled = true},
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

// Terminals that terminal apps can open in, looked up when an app is launched. $TERMINAL wins if it's set (with
// its flags from this list, or "-e" if it isn't listed), then the first of these found on $PATH. Earlier on the
// list == higher preference: reorder it if an undesired terminal is being used.
// xdg-terminal-exec comes first since it opens the user's configured default terminal.
inline const std::vector<TerminalSetting> TERMINALS = {
    {.m_name = "xdg-terminal-exec", .m_flags = {}},
    {.m_name = "kitty", .m_flags = {}},
    {.m_name = "ghostty", .m_flags = {"-e"}},
    {.m_name = "alacritty", .m_flags = {"-e"}},
    {.m_name = "wezterm", .m_flags = {"start", "--"}},
    {.m_name = "konsole", .m_flags = {"-e"}},
    {.m_name = "gnome-terminal", .m_flags = {"--"}},
    {.m_name = "xfce4-terminal", .m_flags = {"-x"}},
    {.m_name = "foot", .m_flags = {}},
    {.m_name = "xterm", .m_flags = {"-e"}},
};

// Flags for a $TERMINAL that isn't in TERMINALS; most terminals take the command to run after -e
inline const std::vector<std::string> UNKNOWN_TERMINAL_FLAGS = {"-e"};

// Queries (and, for descriptions, query words) this short only get in-order matching: typo matching
// needs more letters to mean anything, and description words this short are ignored
inline constexpr size_t SHORT_QUERY_LENGTH = 2;

// Semantic scores rescale cosine similarity linearly so FLOOR -> 0 and CEILING -> 1 (clamped). Unrelated text
// still reaches about 0.5-0.6 similarity with the default model; at or below the floor a result is dropped
// instead of entering the fusion with a meaningless score. Strong matches land around 0.75-0.87. Both
// need recalibration if you change the model.
inline constexpr double SEMANTIC_SIMILARITY_FLOOR = 0.6;
inline constexpr double SEMANTIC_SIMILARITY_CEILING = 0.85;

// The name ranker also matches a file's executable name ("code" for Visual Studio Code), scaled by this so the
// real name wins ties. Skipped when several files share the executable, and for these generic runners.
inline constexpr double EXECUTABLE_NAME_SCALE = 0.85;
inline constexpr std::array<std::string_view, 14> GENERIC_EXECUTABLES = {"env",
                                                                         "sh",
                                                                         "bash",
                                                                         "python",
                                                                         "python3",
                                                                         "java",
                                                                         "wine",
                                                                         "flatpak",
                                                                         "snap",
                                                                         "gtk-launch",
                                                                         "xdg-open",
                                                                         "gio",
                                                                         "kioclient",
                                                                         "kde-open"};

// Name matches scoring below this are dropped: the query's letters were found, but scattered mid-word rather
// than at word starts or in runs (e.g. "fire" in "LibreOffice Impress")
inline constexpr double MIN_NAME_MATCH_SCORE = 0.5;

// Filler words the description and keyword rankers ignore in queries. Rarer words are weighted up automatically, but
// with only a few hundred descriptions that can't tell filler words apart reliably.
inline constexpr std::array<std::string_view, 24> DESCRIPTION_STOP_WORDS = {
    "and", "are",  "for",  "from", "has",  "have", "into", "its",  "not", "of",   "off", "one",
    "our", "than", "that", "the",  "this", "with", "you",  "your", "was", "will", "can", "all"};

// Typo fallback, used when the query's letters aren't all found in order. Similarity is 1 - edits / length,
// where swapping two neighbouring letters counts as one edit (optimal string alignment). The default 0.75
// allows one typo in 4-7 letters and two in 8+. Matches are scaled down so a typo never outranks a real match.
inline constexpr double TYPO_SIMILARITY_CUTOFF = 0.75;
inline constexpr double TYPO_SCORE_SCALE = 0.7;

// Most store tags appended to a Steam game's description (most voted first, skipping tags whose words the
// description already has), and added to its keywords
inline constexpr size_t STEAM_MAX_TAGS = 8;

} // namespace configs