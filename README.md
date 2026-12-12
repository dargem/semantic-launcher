# Hunch

<img width="560" height="531" alt="hunch-demo-github" src="https://github.com/user-attachments/assets/bb034279-cd33-4647-b72f-d52353f7c96a" />

A Wayland-native application launcher for Linux (primarily Arch Linux). It combines fuzzy name matching, keyword and description matching, and semantic vector search, so you can find an app by its name, a typo of its name, or what it does. It also learns from what you launch.

## Features

- **Semantic search**: A local GGUF embedding model (via `llama.cpp`) matches queries by meaning. For example, _"web browser"_ finds Firefox or Chrome, and _"screen recorder"_ finds Spectacle.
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
- **Calculator**: Type a calculation (`2+2*3`, `sqrt(2)`, `5!`, `0xff+1`) and its result appears above the apps; `Enter` copies it to the clipboard. Supports `+ - * / %`, `^` or `**`, `!`, parentheses, `pi`, `tau`, `e`, and `sqrt cbrt abs exp ln log log2 sin cos tan asin acos atan floor ceil round` (radians). A plain number or name (`2048`, `pi`) searches apps as usual; start with `=` to force the calculator (`=pi`).
- **Terminal apps**: TUI and command-line apps open in `$TERMINAL`, or else the first terminal emulator found from a built-in list.
- **Daemon mode**: Indexes once on startup and then opens instantly from a keybinding.

## Prerequisites

- **Linux** with a Wayland compositor that supports Layer Shell (e.g. Hyprland, Sway, KDE Plasma)
- **Qt6** (6.5 or newer: Quick, Network)
- **LayerShellQt**
- **CMake** 3.28 or newer, and a C++23 compiler
- **man-db** (`mandb` and `whatis`, required at configure time): `whatis` gives commands from the `$PATH` source the descriptions semantic search needs
- **Git** (CMake downloads `llama.cpp` and `rapidfuzz` during configuration)
- **A GGUF embedding model** (see below)

On Arch Linux:

```bash
sudo pacman -S --needed base-devel git cmake ninja qt6-base qt6-declarative layer-shell-qt man-db
```

## Getting Started

### 1. Clone the repository

```bash
git clone https://github.com/dargem/hunch.git
cd hunch
```

### 2. Download an embedding model

Place a GGUF embedding model at `models/model.gguf`:

```bash
mkdir -p models
# bge-small-en-v1.5 (q8_0, 37 MB, MIT licensed): the model the defaults were tuned on.
wget -O models/model.gguf https://huggingface.co/CompendiumLabs/bge-small-en-v1.5-gguf/resolve/main/bge-small-en-v1.5-q8_0.gguf
```

At startup the model is looked up in `$HUNCH_MODEL_PATH` (a file path), then in `models/` next to the working directory or the binary, then in `~/.local/share/hunch/models`, `/usr/local/share/hunch/models` and `/usr/share/hunch/models`.

If you use a different model, you may need to recalibrate `SEMANTIC_SIMILARITY_FLOOR` and `SEMANTIC_SIMILARITY_CEILING` in `src/configs.hpp` (see [Configuration](#configuration)).

### 3. Build

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target hunch
```

If `models/model.gguf` exists, it is copied into the build directory at configure time, so `./build/hunch` works straight away. Without it the build still succeeds and the launcher looks for the model at runtime.

### 4. Install (optional)

```bash
sudo cmake --install build
```

This installs the binary and, if present, copies `models/model.gguf` to `<prefix>/share/hunch/models`, where the launcher finds it.

## Usage

### Keys

| Key       | Action                                                   |
| --------- | -------------------------------------------------------- |
| Type      | Search (top 7 results update as you type)                |
| `↑` / `↓` | Move the selection                                       |
| `Enter`   | Launch the selected result (or copy a calculator result) |
| `Esc`     | Hide the launcher                                        |

Click the settings wheel to turn rankers and sources on or off, and hover a result's info icon to see its launch command and score breakdown.

### Standalone mode

```bash
./build/hunch
```

If a daemon is already running, this toggles it instead of starting a second instance.

### Daemon mode

The daemon loads the model and indexes everything once on startup. After that, toggling the launcher is instant.

- `hunch --daemon` (or `-d`): Start the daemon with the UI hidden.
- `hunch --toggle` (or `-t`): Toggle the UI. Running `hunch` with no flags does the same when a daemon is running.
- `hunch --show`: Show the UI.
- `hunch --hide`: Hide the UI.
- `hunch --status` (or `-s`): Check whether the daemon is running.
- `hunch --quit` (or `-q`): Stop the daemon.
- `pkill -USR1 hunch`: Toggle the UI with a signal.

Commands sent while the daemon is still starting up are queued and run once it is ready.

### Hyprland configuration (`hyprland.lua`)

Add the following to your `hyprland.lua` to start the daemon with Hyprland and bind a key to toggle it:

```lua
-- Keybinding to toggle the launcher
hl.bind(mainMod .. " + SPACE", hl.dsp.exec_cmd("hunch --toggle"))

-- Have Hyprland launch the daemon on startup
hl.on("hyprland.start", function()
    hl.exec_cmd("hunch --daemon")
end)

-- (Optional) Layer rules for blur and smooth animations
hl.layer_rule({
    match = { namespace = "hunch" },
    blur = true,
    ignore_alpha = 0.5,
    animation = "popin 80%",
})
```

### Launch history

Launches are saved to `$XDG_STATE_HOME/hunch/history.json` (usually `~/.local/state/hunch/history.json`). Delete the file to reset what the launcher has learned. You can also turn the history ranker off in the settings panel.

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
- `TERMINALS`: Terminal emulators to use for terminal apps, in order of preference, with the flags each needs to run a command. `$TERMINAL` takes priority when set; if it isn't on this list it is run with `-e`.

## Measuring search quality

```bash
./build/hunch --test [FILE]
```

This runs labelled queries (default: `eval/queries.tsv`) through the search, without the UI or launch history. It prints nDCG@7, top-1 accuracy and MRR for each query type, first with the default sources and then with every available source turned on. `eval/sample.tsv` contains the format and more information. `eval/queries.tsv` is not provided since it is labelled for applications on my own machine, the sample can be used as a starting point. Run it before / after changing weights / rankers for testing.

## How ranking works

Each query is sent to several independent rankers. Each one returns its best candidates with a score from 0 to 1. The names below are the ones shown in the settings panel and the score breakdown.

| Ranker                  | Looks at                                                  | Default weight |
| ----------------------- | --------------------------------------------------------- | -------------- |
| **Fuzzy (name)**        | The app's name, and its executable's name                 | 1.0            |
| **Semantic**            | The meaning of the app's description                      | 0.7            |
| **Fuzzy (description)** | Words in the app's description                            | 0.1            |
| **Keywords**            | `.desktop` `Keywords=` / `GenericName=`, Steam store tags | 1.5            |
| **Launch history**      | What you launched for this query before                   | 2.0            |

- **Fuzzy (name)**: Matches the query's letters in order and rewards letters at word starts and runs of consecutive letters, so `vsc` and `visual` both find Visual Studio Code. It also tries the name with punctuation removed. If nothing matches in order, it falls back to an edit-distance score, which catches typos like `konsle`. The executable's name (`code`) is matched too, at a slightly lower score, but only when no other app has the same executable.
- **Semantic**: Embeds every app's description once with the local GGUF model. The query is embedded the same way, and apps are ranked by cosine similarity, comparing the query against every app (exact search). The similarity is rescaled so `SEMANTIC_SIMILARITY_FLOOR` maps to 0 and `SEMANTIC_SIMILARITY_CEILING` maps to 1, which keeps its scores comparable with the other rankers. Anything at or below the floor is dropped. It skips queries of two letters or fewer, where meaning is unreliable, and bare commands with no description (an app with none is embedded by its name instead). Embeddings are cached by the text embedded, so re-indexing only embeds new ones.
- **Keywords** and **Fuzzy (description)**: Both match query words against words in the app, either exactly, by prefix or (for descriptions only) with a small typo. Each query word is weighted by how rare it is across all apps, so `editor` counts for less than `hexadecimal`. The word scores are then combined so that matching more words scores higher. The description ranker ignores short and filler words. The keyword ranker ignores only filler words, matches short words exactly, and scales its score by the share of query words that matched. The description ranker has a low weight because the semantic and keyword rankers mostly cover what it finds.
- **Launch history**: Suggests the apps you launched for this query before, or for a query that starts the same way (typing `fi` after launching Firefox from `fire`). The score grows with the number of times you picked the app and with how much of the earlier query you have typed. This ranker also provides the usage boost described below.

**Fusion**: Each ranker adds `weight × score²` (`FUSION_POWER` = 2) for each candidate it returns, and the total is divided by the sum of the active weights. Squaring the score lets one confident ranker beat several unsure ones, and results that several rankers return add up. Rankers you turn off in the settings panel, or with a weight of 0, are left out.

**Usage boost**: The fused score is then multiplied by `(1 + PRIOR_BOOST × prior) / (1 + PRIOR_BOOST)`, where the prior is between 0 and 1. The prior comes from how often you launch an app, with counts fading over time, and for Steam games from playtime and how recently you played. It only reorders results that already matched, so a favourite app moves ahead of an equally good match without beating a clearly better one.

## Caveats

The launcher works on any machine that meets the prerequisites, but it was built for Arch so the only package manager based aggregator is Pacman. PRs adding other package managers are welcome. Idle effectively private (unique to this process) memory usage is effectively ~85 MB. A decent portion of this is from the 37MB model which is readonly so it can get dropped without swapping under memory pressure. RSS is ~150MB and the rest of the usage is from shared libraries like Qt and libc which other programs use too.

## License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.
