#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Whether its terminal or direct launched
enum class LaunchType
{
    TERMINAL = 0, // Will terminal default
    DIRECT = 1,   // Might want a 3rd member for if its iffy...
};

struct File
{
    std::string m_name{};
    std::filesystem::path m_executable{};
    std::vector<std::string> m_args{};     // Arguments for the executable, already split (no shell quoting)
    std::string m_description{};           // Short description of the file
    std::vector<std::string> m_keywords{}; // Search terms beyond name and description (.desktop Keywords=, ...)
    LaunchType m_launch_type{LaunchType::TERMINAL};
    std::optional<std::filesystem::path> m_icon{};
    bool m_command_line{false}; // Found as a bare command (pacman, $PATH); an app entry for it replaces it
    // Use another program recorded (Steam's playtime), a hint of what the user likes
    uint32_t m_playtime_minutes{0};
    int64_t m_last_played{0}; // Unix time, 0 if unknown
};

// How a single ranker contributed to a fused result
struct RankerContribution
{
    std::string m_ranker{};
    double m_weight{0.0};
    bool m_enabled{false};               // false if the ranker was skipped (disabled or weight <= 0)
    std::optional<double> m_raw_score{}; // empty if the ranker did not return this result
    double m_contribution{0.0};          // share of the fused score; contributions sum to m_score
};

enum class ResultKind
{
    APP,        // m_file is launched on activation
    CALCULATOR, // m_file.m_name holds the result, which activation copies to the clipboard
};

/* A result of the search */
struct Result
{
    File m_file;
    ResultKind m_kind{ResultKind::APP};
    float m_score{0.0f};                           // Score of a result: [0, 1] 1 is ideal
    std::vector<RankerContribution> m_breakdown{}; // Filled in by Database when fusing rankers
};