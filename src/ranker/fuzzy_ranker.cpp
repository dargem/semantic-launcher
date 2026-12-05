#include "src/ranker/fuzzy_ranker.hpp"

#include "src/configs.hpp"
#include "src/utils/text_utils.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>

namespace
{
// "R.E.P.O." -> "REPO", "osu!lazer" -> "osulazer": ASCII punctuation dropped, spaces and everything else kept
std::string without_punctuation(std::string_view name)
{
    std::string out;
    out.reserve(name.size());
    for (char c : name)
    {
        const auto u = static_cast<unsigned char>(c);
        const bool punctuation = u < 0x80 && u != ' ' && !std::isalnum(u);
        if (!punctuation) { out += c; }
    }
    return out;
}

// The executable's file name, lowercased, without a launcher-ish extension ("Foo-1.2.AppImage" -> "foo-1.2")
std::string executable_stem(const std::filesystem::path& executable)
{
    std::string name = text_utils::to_lower(executable.filename().string());
    for (std::string_view extension : {".appimage", ".sh", ".py", ".x86_64", ".exe"})
    {
        if (name.size() > extension.size() && name.ends_with(extension))
        {
            name.resize(name.size() - extension.size());
            break;
        }
    }
    return name;
}
} // namespace

void FuzzyRanker::build_index(const std::vector<File>& files)
{
    // An executable shared by several files (steam, flatpak, env) names none of them
    std::unordered_map<std::string, size_t> executable_uses;
    for (const auto& file : files) { ++executable_uses[executable_stem(file.m_executable)]; }

    m_targets.clear();
    m_targets.reserve(files.size());
    for (const auto& file : files)
    {
        NameTargets targets{.m_name = fuzzy_match::make_target(file.m_name)};

        if (std::string stripped = without_punctuation(file.m_name); !stripped.empty() && stripped != file.m_name)
        {
            targets.m_without_punctuation = fuzzy_match::make_target(stripped);
        }

        const std::string executable = executable_stem(file.m_executable);
        const bool generic =
            std::ranges::find(configs::GENERIC_EXECUTABLES, executable) != configs::GENERIC_EXECUTABLES.end();
        if (!executable.empty() && !generic && executable_uses[executable] == 1 && executable != targets.m_name.m_text)
        {
            targets.m_executable = fuzzy_match::make_target(executable);
        }

        m_targets.push_back(std::move(targets));
    }
}

std::vector<Match> FuzzyRanker::get_best(std::string_view query, size_t n) const
{
    if (m_targets.empty() || query.empty() || n == 0) { return {}; }

    const fuzzy_match::QueryMatcher matcher(text_utils::to_lower(query));

    std::vector<Match> scored;
    for (size_t i = 0; i < m_targets.size(); ++i)
    {
        const auto& targets = m_targets[i];
        double score = matcher.name_score(targets.m_name);
        if (targets.m_without_punctuation)
        {
            score = std::max(score, matcher.name_score(*targets.m_without_punctuation));
        }
        if (targets.m_executable)
        {
            score = std::max(score, configs::EXECUTABLE_NAME_SCALE * matcher.name_score(*targets.m_executable));
        }
        if (score > 0.0) { scored.push_back({.m_id = i, .m_score = static_cast<float>(score)}); }
    }

    return top_n(std::move(scored), n);
}
