# 3.28 for FetchContent_Declare(EXCLUDE_FROM_ALL)
cmake_minimum_required(VERSION 3.28)

project(semantic-launcher VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(usearch 
    GIT_REPOSITORY https://github.com/unum-cloud/USearch.git
    GIT_TAG a985f77553d2d58d5ef1516eafaae81480bb3c30 # v2.26.6 (newer main drops usearch::usearch)
)
FetchContent_MakeAvailable(usearch)

# llama.cpp is linked statically and kept out of `cmake --install`: otherwise installing would also copy its
# shared libraries, headers and CMake/pkg-config files into the prefix, clashing with a system llama.cpp
set(BUILD_SHARED_LIBS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
FetchContent_Declare(llama_cpp
    GIT_REPOSITORY https://github.com/ggerganov/llama.cpp
    GIT_TAG b10830
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(llama_cpp)

FetchContent_Declare(rapidfuzz
  GIT_REPOSITORY https://github.com/rapidfuzz/rapidfuzz-cpp.git
  GIT_TAG 82662f3623b3ca3645e543f677fc32fb8bd1fb95) # v3.3.4
FetchContent_MakeAvailable(rapidfuzz)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick Network)
find_package(LayerShellQt REQUIRED)

# whatis (man-db) gives commands from the $PATH source their descriptions; without them those commands get no
# embeddings and rank much worse, so man-db is required rather than optional
find_program(MANDB_EXECUTABLE mandb REQUIRED)
find_program(WHATIS_EXECUTABLE whatis REQUIRED)

qt_standard_project_setup()

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

qt_add_executable(semantic-launcher
    src/main.cpp
    src/engine/search_engine.cpp
    src/engine/defaults.cpp
    src/eval/evaluate.cpp
    src/data/database.cpp
    src/data/launch_history.cpp
    src/data/sources/application.cpp
    src/data/sources/pacman.cpp
    src/data/sources/path.cpp
    src/embedder/embedder.cpp
    src/launcher/launcher.cpp
    src/data/sources/appimage.cpp
    src/utils/desktop_utils.cpp
    src/utils/steam_metadata.cpp
    src/daemon/ipc.cpp
    src/ranker/fuzzy_ranker.cpp
    src/ranker/history_ranker.cpp
    src/ranker/semantic_ranker.cpp
    src/ranker/fuzzy_desc_ranker.cpp
    src/ranker/keyword_ranker.cpp
    src/ranker/word_ranker.cpp
    src/ranker/fuzzy_match.cpp
)

# The model is optional at build time: it can also be installed separately or pointed to at runtime
# (see configs::resolve_model_path). When present it's copied next to the binary so ./build/semantic-launcher works.
set(SEMANTIC_LAUNCHER_MODEL ${CMAKE_CURRENT_SOURCE_DIR}/models/model.gguf)
if(EXISTS ${SEMANTIC_LAUNCHER_MODEL})
    file(COPY ${SEMANTIC_LAUNCHER_MODEL} DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/models)
else()
    message(WARNING "No embedding model at models/model.gguf: the launcher will look for one at runtime "
                    "(see README, or set SEMANTIC_LAUNCHER_MODEL_PATH).")
endif()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(semantic-launcher
    URI SemanticLauncher
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/components/AppIcon.qml
        qml/components/BusyBanner.qml
        qml/components/Collapsible.qml
        qml/components/Divider.qml
        qml/components/ResultDelegate.qml
        qml/components/ResultDetails.qml
        qml/components/ScoreBadge.qml
        qml/components/SearchBar.qml
        qml/components/SettingToggle.qml
        qml/components/SettingsPanel.qml
)

target_link_libraries(semantic-launcher
    PRIVATE Qt6::Quick
    PRIVATE Qt6::Network
    PRIVATE LayerShellQt::Interface
    PRIVATE usearch::usearch
    PRIVATE llama
    PRIVATE rapidfuzz::rapidfuzz
)

include(GNUInstallDirs)
install(TARGETS semantic-launcher)
# resolve_model_path() looks in <bin>/../share/semantic-launcher/models
if(EXISTS ${SEMANTIC_LAUNCHER_MODEL})
    install(FILES ${SEMANTIC_LAUNCHER_MODEL} DESTINATION ${CMAKE_INSTALL_DATADIR}/semantic-launcher/models)
endif()