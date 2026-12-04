# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Wayland-native (Qt6 + LayerShellQt) application launcher for Linux that fuses fuzzy matching (rapidfuzz) with semantic vector search (llama.cpp embeddings + usearch). C++23.

## Commands

```bash
# Configure + build (matches CI; deps usearch, llama.cpp, rapidfuzz are pulled via FetchContent)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target semantic-launcher

# Formatting check (CI fails on any diff)
find src -type f \( -name "*.cpp" -o -name "*.hpp" \) -exec clang-format --dry-run --Werror {} +
# Apply formatting
find src -type f \( -name "*.cpp" -o -name "*.hpp" \) -exec clang-format -i {} +

# Run
./build/semantic-launcher            # foreground (or toggles a running daemon)
./build/semantic-launcher --daemon   # index once, UI hidden; control with --toggle/--show/--hide/--status/--quit
```

There is no test suite. CMake requires `mandb` and `whatis` on the system, and a GGUF embedding model at `models/model.gguf` (copied into the build dir at configure time; can be overridden with `SEMANTIC_LAUNCHER_MODEL_PATH`).

## Architecture

Includes are written relative to the repo root (`#include "src/data/database.hpp"`).

**Startup flow** (`src/main.cpp`): parses CLI args into `ipc::Command`. Any non-daemon command is a client: it sends the command over a `QLocalSocket` (`src/daemon/ipc.*`) to a running daemon and exits. Otherwise it first claims the socket with `ipc::Server::listen()` (before any slow work, so commands sent during startup queue up for this instance instead of spawning another), then constructs `SearchEngine` (loads the embedding model, then indexes on a worker thread; `busy` until done), loads `qml/Main.qml`, configures the LayerShellQt overlay, sets the server's command handler, and routes `SIGUSR1` (toggle) / `SIGINT` / `SIGTERM` through a socketpair into the Qt event loop.

**Data pipeline**:
1. **Aggregators** (`src/data/sources/`, implement `IAggregate`) discover launchable items into a shared `std::vector<File>`; a file's index is its ID until the next re-aggregation. Dedup is via a `membership` map keyed on name and on `executable filename + '\0' + args` (so e.g. multiple Steam games sharing one executable stay distinct). Startup on/off state and order come from `configs::DEFAULT_AGGREGATORS` (Pacman and $PATH off by default; order matters since `.desktop` entries overwrite earlier matches); each also self-checks `check_applicable()`. `Database::reaggregate()` wipes files and re-runs the enabled aggregators, then rebuilds every ranker's index (disabled ones included). `SemanticRanker` caches embeddings by description, so rebuilds only embed new ones. The `.desktop` aggregator fills in Steam games' (`steam://rungameid/<appid>`) descriptions from Steam's local caches via `src/utils/steam_metadata.*`: store snippet from `userdata/*/config/librarycache/<appid>.json` plus deduplicated store tags from binary `appcache/appinfo.vdf` (names from `localconfig.vdf`); demos borrow their parent game's.
2. **Rankers** (`src/ranker/`, implement `IRanker`) get `build_index(files)` once after aggregation and answer `get_best(query, n)` with `Match{m_id, m_score}` (id = index into the files passed to `build_index`, score in [0, 1]). Current rankers: `FuzzyRanker` (name: in-order letter matching that rewards word starts and runs, with an edit-distance typo fallback), `FuzzyDescRanker` (description: per-word exact/prefix/typo matching, each query word weighted by its rarity across descriptions, filler words skipped); both use `src/ranker/fuzzy_match.*`. `SemanticRanker` (embeds `m_description` via `Embedder`, cosine search in usearch, score = cosine similarity; results with similarity ≤ 0 and files with empty descriptions are left out).
3. **Fusion** (`Database::get_best`, `src/data/database.cpp`): weighted CombSUM over each ranker's top `max(n, 50)` candidates, keyed by file id; only the final top `n` are turned into `Result`s (copying the `File` and building the per-ranker breakdown). A candidate's score is normalized by the sum of weights of the rankers that *returned* it (not total weight), so a ranker that doesn't apply to an item doesn't dilute its score. Rankers that are disabled or have weight ≤ 0 are skipped entirely. Weights and startup enabled state live in `configs::DEFAULT_RANKERS`.

**UI bridge** (`src/engine/search_engine.*`): `SearchEngine` is exposed to QML as the `searchEngine` context property; `search()` is called on every keystroke (returns top 7) and `launch(index)` on activation. The settings wheel in the UI calls `setRankerEnabled` (takes effect right away and re-runs the last query) and `setAggregatorEnabled` (re-aggregates on a `QThread`; `busy` is true and searches are paused until it finishes, then the last query runs again). `SearchResultModel` is a `QAbstractListModel` with roles `Name`, `Icon`, `execPath`, `Score`, `Description`, `IsTerminal`.
**Launching** (`src/launcher/`): `File::m_launch_type` decides direct exec vs. running inside a terminal; the terminal is the first available entry in `configs::TERMINALS`.

## Configuration

All tunables are compile-time constants in `src/configs.hpp` (model name/path resolution, default ranker/aggregator settings and weights, terminal preference list, fuzzy matching thresholds and description stop words). The README's mention of `SEMANTIC_ACCEPTED_K` / `FUZZY_ACCEPTED_*` is outdated.

## Style

`.clang-format` (LLVM-based, Allman braces, 4-space indent, 120 columns, short blocks/ifs on one line allowed) is enforced in CI. Members use `m_` prefix; functions and variables are `snake_case`.
