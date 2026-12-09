# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Wayland-native (Qt6 + LayerShellQt) application launcher for Linux that fuses fuzzy matching (rapidfuzz) with semantic vector search (llama.cpp embeddings, exact cosine search). C++23.

## Commands

```bash
# Configure + build (matches CI; deps llama.cpp and rapidfuzz are pulled via FetchContent)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target hunch

# Formatting check (CI fails on any diff)
find src -type f \( -name "*.cpp" -o -name "*.hpp" \) -exec clang-format --dry-run --Werror {} +
# Apply formatting
find src -type f \( -name "*.cpp" -o -name "*.hpp" \) -exec clang-format -i {} +

# Run
./build/hunch            # foreground (or toggles a running daemon)
./build/hunch --daemon   # index once, UI hidden; control with --toggle/--show/--hide/--status/--quit

# Search quality check: runs eval/queries.tsv through Database::get_best, prints nDCG@7 / top-1 / MRR per query type,
# once with the default sources and once with every applicable source enabled
./build/hunch --test [FILE]
```

There is no unit test suite; `--test` (`src/eval/evaluate.*`) is an offline search-quality check against labelled queries in `eval/queries.tsv` (tab separated: type, query, then app name / grade pairs; 3 = wanted). Its labels match this machine's installed apps, and labels for missing apps are ignored. Run it before and after changing a ranker, weights or fusion. A GGUF embedding model is expected at `models/model.gguf` (copied into the build dir at configure time if present, configure only warns when it's missing; can be overridden with `HUNCH_MODEL_PATH`). CMake requires `mandb` and `whatis` (man-db) on purpose: `whatis` gives `$PATH` commands their descriptions, without which they get no embeddings.

## Architecture

Includes are written relative to the repo root (`#include "src/data/database.hpp"`).

**Startup flow** (`src/main.cpp`): `--test` is handled first and runs offline (no UI, no socket). Otherwise it parses CLI args into `ipc::Command`. Any non-daemon command is a client: it sends the command over a `QLocalSocket` (`src/daemon/ipc.*`) to a running daemon and exits. Otherwise it first claims the socket with `ipc::Server::listen()` (before any slow work, so commands sent during startup queue up for this instance instead of spawning another), then constructs `SearchEngine` (builds the `Database` from `src/engine/defaults.*`, shared with `--test`; loads the embedding model, then indexes on a worker thread; `busy` until done), loads `qml/Main.qml` (rendered with the Qt Quick software renderer unless `QT_QUICK_BACKEND` is set: the GL drivers would otherwise stay resident in the daemon, so avoid QML that needs shader effects or `layer`), configures the LayerShellQt overlay, sets the server's command handler, and routes `SIGUSR1` (toggle) / `SIGINT` / `SIGTERM` through a socketpair into the Qt event loop.

**Data pipeline**:
1. **Aggregators** (`src/data/sources/`, implement `IAggregate`) discover launchable items into a shared `std::vector<File>`; a file's index is its ID until the next re-aggregation. Dedup is via a `membership` map keyed on name and on `executable filename + '\0' + args` (so e.g. multiple Steam games sharing one executable stay distinct), plus resolved-executable keys (`IAggregate::resolve_executable`, symlinks followed). Pacman and $PATH add through `IAggregate::add_command`, which marks files `m_command_line` and folds aliases (a symlink to the same program with the same description, e.g. rvim → vim) into one entry, adding their names as keywords. A `.desktop` entry that is the only one launching a program replaces a bare command for it (`discord` → Discord, `vlc` → VLC media player) and keeps the command's name as a keyword; an AppImage defers to a `.desktop` entry that launches it. Names match case-sensitively on purpose (`cmake` the command vs `CMake` the GUI). Startup on/off state and order come from `configs::DEFAULT_AGGREGATORS` (Pacman and $PATH off by default; order matters since `.desktop` entries overwrite earlier matches); each also self-checks `check_applicable()`. `Database::reaggregate()` wipes files and re-runs the enabled aggregators, then rebuilds every ranker's index (disabled ones included). `SemanticRanker` caches embeddings by embedded text, so rebuilds only embed new ones. The `.desktop` aggregator fills in Steam games' (`steam://rungameid/<appid>`) descriptions from Steam's local caches via `src/utils/steam_metadata.*`: store snippet from `userdata/*/config/librarycache/<appid>.json` plus deduplicated store tags from binary `appcache/appinfo.vdf` (names from `localconfig.vdf`); demos borrow their parent game's. It also sets `File::m_playtime_minutes` / `m_last_played` from `localconfig.vdf`.
2. **Rankers** (`src/ranker/`, implement `IRanker`) get `build_index(files)` once after aggregation and answer `get_best(query, n)` with `Match{m_id, m_score}` (id = index into the files passed to `build_index`, score in [0, 1]). Current rankers: `FuzzyRanker` (name: in-order letter matching that rewards word starts and runs, with an edit-distance typo fallback; also tries the name without punctuation, and the executable's name scaled by `configs::EXECUTABLE_NAME_SCALE` when no other file shares it), `FuzzyDescRanker` (description) and `KeywordRanker` (`File::m_keywords`: `.desktop` `Keywords=` + `GenericName=`, Steam store tags), both subclasses of `WordRanker` (per-word exact/prefix/typo matching, each query word weighted by its rarity across files, noisy-OR across words; subclasses pick the file's words and which query words count: the description ranker skips short and filler words, the keyword ranker only filler words, with short words matching exactly; the keyword ranker also turns off typo matching and scales scores by the share of query words matched). All of these use `src/ranker/fuzzy_match.*`. `SemanticRanker` (embeds `m_description` via `Embedder`, exact cosine search by scanning every vector (faster than an approximate index at a few thousand items, and nothing to build), score = cosine similarity rescaled between the floor and ceiling; an app entry with no description embeds its name instead, bare commands with none are left out; results at or below the floor and queries of `configs::SHORT_QUERY_LENGTH` letters or fewer are left out). `HistoryRanker` (apps previously launched for this query or one it's a prefix of / that's a prefix of it, from `LaunchHistory`).
3. **Fusion** (`Database::get_best`, `src/data/database.cpp`): weighted power sum over each ranker's top `max(n, 50)` candidates, keyed by file id. Each ranker adds `weight * score^configs::FUSION_POWER` (score clamped to [0, 1]) for every candidate it returns, and the sum is divided by the total active weight to give a [0, 1] score (1 = a perfect score from every active ranker). Raw scores are used, not ranks, so a ranker's confidence carries over; this relies on scores being comparable across rankers (notably the semantic floor/ceiling rescale). A ranker that doesn't return an item adds nothing, so results several rankers agree on rise, and the power above 1 lets one confident ranker outweigh several weak ones. Then a usage boost: while a ranker with `IRanker::has_prior()` is active (the history ranker: decayed launch count, or Steam playtime/recency for games), each candidate's score becomes `score * (1 + PRIOR_BOOST * prior) / (1 + PRIOR_BOOST)`, so it only reorders things that already matched. Only the final top `n` are turned into `Result`s (copying the `File` and building the per-ranker breakdown plus a "Usage boost" entry; contributions sum to the score). Rankers that are disabled or have weight ≤ 0 are skipped entirely. Weights (name and description fuzzy rankers have separate ones) and startup enabled state live in `configs::DEFAULT_RANKERS`.

**UI bridge** (`src/engine/search_engine.*`): `SearchEngine` is exposed to QML as the `searchEngine` context property; `search()` is called on every keystroke (returns top 7, plus a calculator row first when `calculator::calculate` (`src/calculator/*`, a small recursive-descent evaluator) accepts the query: it starts with `=` or does arithmetic, so a lone number or name stays an app search; the row is shown during indexing too) and `launch(index)` on activation, which copies a calculator row's result to the clipboard instead, and otherwise also records the launch with the last query in the shared `LaunchHistory` (`src/data/launch_history.*`: decayed counts per app and per (normalized query, app), saved atomically to `$XDG_STATE_HOME/hunch/history.json` on every launch). `--test` uses an empty in-memory history, so results don't depend on what was launched (Steam playtime still counts). The settings wheel in the UI calls `setRankerEnabled` (takes effect right away and re-runs the last query) and `setAggregatorEnabled` (re-aggregates on a `QThread`; `busy` is true and searches are paused until it finishes, then the last query runs again). `SearchResultModel` is a `QAbstractListModel` with roles `Name`, `Icon`, `execPath`, `Score`, `Description`, `IsTerminal`, `Args`, `Breakdown`, `IsCalculator` (`Result::m_kind`).
**Launching** (`src/launcher/`): `File::m_launch_type` decides direct exec vs. running inside a terminal; the terminal is `$TERMINAL` if set (flags from `configs::TERMINALS` if listed, else `-e`), otherwise the first entry of `configs::TERMINALS` on `$PATH`, looked up on every launch. No terminal is not fatal: only terminal apps fail to launch.

## Configuration

All tunables are compile-time constants in `src/configs.hpp` (model name/path resolution, default ranker/aggregator settings, fusion weights and power, terminal preference list, fuzzy matching thresholds and description stop words). The README's mention of `SEMANTIC_ACCEPTED_K` / `FUZZY_ACCEPTED_*` is outdated.

## Style

`.clang-format` (LLVM-based, Allman braces, 4-space indent, 120 columns, short blocks/ifs on one line allowed) is enforced in CI. Members use `m_` prefix; functions and variables are `snake_case`.
