# Semantic Launcher

A Wayland-native application launcher for Linux (primarily Arch Linux). It combines fuzzy name matching, keyword and description matching, and semantic vector search, so you can find an app by its name, a typo of its name, or what it does. It also learns from what you launch.

## Features

- **Semantic search**: A local GGUF embedding model (via `llama.cpp`) and a vector index (`usearch`) match queries by meaning. For example, _"web browser"_ finds Firefox or Chrome, and _"screen recorder"_ finds Spectacle.
- **Fuzzy name matching**: Matches letters in order and rewards word starts and runs, so `vsc` finds Visual Studio Code. Typos (`konsle` → Konsole) are caught by an edit-distance fallback (`rapidfuzz`). Executable names also match, so `code` finds Visual Studio Code.
- **Keyword and description matching**: Matches query words against `.desktop` `Keywords=` / `GenericName=`, Steam store tags and app descriptions. Rare words count for more than common ones.
- **Learns from your launches**: The app you picked for a query, or for a query that starts the same way, is ranked higher next time. Apps you launch often get a small boost when they already match. Launch counts fade over time.
- **Score fusion**: Each ranker's scores are combined with a weighted power sum, so a result several rankers agree on rises, and one confident match can beat several weak ones.
- **Sources**:
  - **Desktop entries**: Standard system and user `.desktop` files.
  - **AppImages**: AppImages in `~`, `~/Applications`, `~/AppImages` and `~/.local/bin`. Names and icons are read from each AppImage's embedded `.desktop` entry.
  - **Steam games**: Installed games get descriptions from Steam's local caches (store snippet and top store tags). Playtime and last-played date boost the games you play most.
  - **Pacman** _(off by default)_: Executables from explicitly installed packages, with their package descriptions.
  - **$PATH** _(off by default)_: Every command on your `$PATH`, described by its man page summary (`whatis`).
  - Duplicates are merged: aliases of the same program (e.g. `rvim` → `vim`) become one entry, and a `.desktop` entry replaces the bare command it launches (`vlc` → VLC media player).
- **Settings panel**: Turn rankers and sources on or off at runtime from the settings wheel. Changing a source re-indexes in the background.
- **Score breakdown**: Hover the info icon on a result to see what it launches and how much each ranker added to its score.
- **Terminal apps**: TUI and command-line apps open in the first available terminal emulator.
- **Daemon mode**: Indexes once on startup and then opens instantly from a keybinding.

## Prerequisites

- **Linux** with a Wayland compositor that supports Layer Shell (e.g. Hyprland, Sway, KDE Plasma)
- **Qt6** (6.5 or newer: Quick, Network)
- **LayerShellQt**
- **CMake** 3.28 or newer, and a C++23 compiler
- **man-db** (`mandb` and `whatis`, required at configure time)
- **Git** (CMake downloads `llama.cpp`, `usearch` and `rapidfuzz` during configuration)
- **A GGUF embedding model** (see below)

On Arch Linux:

```bash
sudo pacman -S --needed base-devel git cmake ninja qt6-base qt6-declarative layer-shell-qt man-db
```

## Getting Started

### 1. Clone the repository

```bash
git clone https://github.com/dargem/semantic-launcher.git
cd semantic-launcher
```

### 2. Download an embedding model

Place a GGUF embedding model at `models/model.gguf`:

```bash
mkdir -p models
# Example: a small, fast embedding model, this was the modelled used when tuning configs so it is suggested
wget -O models/model.gguf https://huggingface.co/second-state/BGE-Micro-v2-GGUF/resolve/main/bge-micro-v2-Q8_0.gguf
```

At startup the model is looked up in `$SEMANTIC_LAUNCHER_MODEL_PATH` (a file path), then in `models/` next to the working directory or the binary, then in `~/.local/share/semantic-launcher/models`, `/usr/local/share/semantic-launcher/models` and `/usr/share/semantic-launcher/models`.

If you use a different model, you may need to recalibrate `SEMANTIC_SIMILARITY_FLOOR` and `SEMANTIC_SIMILARITY_CEILING` in `src/configs.hpp` (see [Configuration](#configuration)).

### 3. Build

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target semantic-launcher
```

The model is copied into the build directory at configure time, so `./build/semantic-launcher` works straight away.

### 4. Install (optional)

```bash
sudo cmake --install build
```

This installs the binary and copies `models/` to `<prefix>/share/semantic-launcher/models`, where the launcher finds it.

## Usage

### Keys

| Key       | Action                                    |
| --------- | ----------------------------------------- |
| Type      | Search (top 7 results update as you type) |
| `↑` / `↓` | Move the selection                        |
| `Enter`   | Launch the selected result                |
| `Esc`     | Hide the launcher                         |

Click the settings wheel to turn rankers and sources on or off, and hover a result's info icon to see its launch command and score breakdown.

### Standalone mode

```bash
./build/semantic-launcher
```

If a daemon is already running, this toggles it instead of starting a second instance.

### Daemon mode

The daemon loads the model and indexes everything once on startup. After that, toggling the launcher is instant.

- `semantic-launcher --daemon` (or `-d`): Start the daemon with the UI hidden.
- `semantic-launcher --toggle` (or `-t`): Toggle the UI. Running `semantic-launcher` with no flags does the same when a daemon is running.
- `semantic-launcher --show`: Show the UI.
- `semantic-launcher --hide`: Hide the UI.
- `semantic-launcher --status` (or `-s`): Check whether the daemon is running.
- `semantic-launcher --quit` (or `-q`): Stop the daemon.
- `pkill -USR1 semantic-launcher`: Toggle the UI with a signal.

Commands sent while the daemon is still starting up are queued and run once it is ready.

### Hyprland configuration (`hyprland.lua`)

Add the following to your `hyprland.lua` to start the daemon with Hyprland and bind a key to toggle it:

```lua
-- Keybinding to toggle the launcher
hl.bind(mainMod .. " + SPACE", hl.dsp.exec_cmd("semantic-launcher --toggle"))

-- Have Hyprland launch the daemon on startup
hl.on("hyprland.start", function()
    hl.exec_cmd("semantic-launcher --daemon")
end)

-- (Optional) Layer rules for blur and smooth animations
hl.layer_rule({
    match = { namespace = "semantic-launcher" },
    blur = true,
    ignore_alpha = 0.5,
    animation = "popin 80%",
})
```

### Launch history

Launches are saved to `$XDG_STATE_HOME/semantic-launcher/history.json` (usually `~/.local/state/semantic-launcher/history.json`). Delete the file to reset what the launcher has learned. You can also turn the history ranker off in the settings panel.

## Configuration

All settings are compile-time constants in `src/configs.hpp`. Rebuild after changing them. The main ones:

- `MODEL_NAME`: The model's filename inside `models/`.
- `DEFAULT_RANKERS`: Which rankers are on at startup and their fusion weights (`FUZZY_NAME_WEIGHT`, `SEMANTIC_WEIGHT`, `FUZZY_DESC_WEIGHT`, `KEYWORD_WEIGHT`, `HISTORY_WEIGHT`).
- `DEFAULT_AGGREGATORS`: Which sources are on at startup. Order matters, because later sources overwrite entries found by earlier ones.
- `FUSION_POWER`: How strongly one confident ranker outweighs several weak ones (1 is a plain weighted sum).
- `PRIOR_BOOST`, `HISTORY_HALF_LIFE_DAYS`, `STEAM_PLAYTIME_HALF_PRIOR_HOURS`, `STEAM_RECENCY_HALF_LIFE_DAYS`: How much usage and Steam playtime boost results, and how fast that fades.
- `SEMANTIC_SIMILARITY_FLOOR` / `SEMANTIC_SIMILARITY_CEILING`: The cosine similarity range mapped to semantic scores of 0 to 1. Results at or below the floor are dropped. Tuned for the example model, so recalibrate them if you change models.
- `MIN_NAME_MATCH_SCORE`, `TYPO_SIMILARITY_CUTOFF`, `TYPO_SCORE_SCALE`: Fuzzy and typo matching thresholds.
- `APPIMAGE_DIRS`: Folders searched for AppImages. Each one found is run with `--appimage-extract` to read its metadata, so only list folders with apps you trust.
- `TERMINALS`: Terminal emulators to use for terminal apps, in order of preference. A terminal that isn't listed won't be used.

## Measuring search quality

```bash
./build/semantic-launcher --test [FILE]
```

This runs labelled queries (default: `eval/queries.tsv`) through the search, without the UI or launch history. It prints nDCG@7, top-1 accuracy and MRR for each query type, first with the default sources and then with every available source turned on. `eval/sample.csv` contains the format and more information. `eval/queries.tsv` is not provided since it is labelled for applications on my own machine, the sample can be used as a starting point. Run it before / after changing weights / rankers for testing.

## Caveats

The launcher works on any machine that meets the prerequisites, but it was built for Arch so the only package manager based aggregator is Pacman. PRs adding other package managers are welcome.

## License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.
