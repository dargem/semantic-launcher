#pragma once

#include "src/data/result.hpp"
#include <QStandardPaths>
#include <QString>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Abstract aggregator
class IAggregate
{
public:
    // Validity check on whether this aggregation check should be used, i.e. pacman aggregator should check this system
    // is actually using pacman as its package manager
    virtual bool check_applicable() const = 0;

    // Take files and and a membership set, adds stuff it aggregates to files (checking for duplicates with membership)
    virtual void aggregate(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership) const = 0;

    // Human readable name, shown in the settings panel
    virtual std::string_view name() const = 0;

    virtual ~IAggregate() = default;

protected:
    static std::vector<std::string> search_terms(const File& file)
    {
        std::vector<std::string> terms;
        // Names match exactly: "CMake" (cmake-gui) and the "cmake" command are different programs. The same program
        // under another name is caught by its executable instead (command_key)
        if (!file.m_name.empty()) terms.push_back(file.m_name);
        if (!file.m_executable.empty())
        {
            // Some apps have the same executable (e.g. steam) with "specification" via args
            // So to stop improper collisions we concat filename with arguments
            // Linux filenames and arguments can't contain a null terminator, so it's a safe separator
            std::string term = file.m_executable.filename();
            term += '\0';
            for (const auto& arg : file.m_args)
            {
                term += arg;
                term += '\0';
            }
            terms.push_back(term);
        }
        return terms;
    }

    static std::optional<size_t> find_membership(const std::unordered_map<std::string, size_t>& membership,
                                                 const File& file)
    {
        for (const auto& term : search_terms(file))
        {
            if (auto it = membership.find(term); it != membership.end()) { return it->second; }
        }
        return std::nullopt;
    }

    // Appends a file and returns its index
    static size_t add_file(std::vector<File>& files, const File& file)
    {
        files.push_back(file);
        return files.size() - 1;
    }

    // The executable with symlinks resolved (bare names looked up in $PATH), or nothing if it can't be found
    static std::optional<std::filesystem::path> resolve_executable(const std::filesystem::path& executable)
    {
        if (executable.empty()) { return std::nullopt; }
        std::filesystem::path path = executable;
        if (!path.is_absolute())
        {
            const QString found = QStandardPaths::findExecutable(QString::fromStdString(executable.string()));
            if (found.isEmpty()) { return std::nullopt; }
            path = found.toStdString();
        }
        std::error_code ec;
        auto canonical = std::filesystem::canonical(path, ec);
        if (ec) { return std::nullopt; }
        return canonical;
    }

    // Membership key under which bare commands (pacman, $PATH) register their resolved executable, so an app entry
    // launching the same program (with or without arguments, or through a symlink) can replace them
    static std::string command_key(const std::filesystem::path& resolved) { return '\x01' + resolved.string(); }

    // Membership key under which a .desktop entry registers the resolved executable it alone launches, so an
    // AppImage it already launches isn't added twice
    static std::string app_entry_key(const std::filesystem::path& resolved) { return '\x02' + resolved.string(); }

    // Adds a bare command, or folds it into an existing one: either the same file (by name or executable), or an
    // alias of one, i.e. a symlink to the same program with the same description ("rvim" -> "vim"). An alias's
    // name becomes a keyword of the entry it folds into, and the entry is named after the real program file.
    static void add_command(std::vector<File>& files, std::unordered_map<std::string, size_t>& membership, File file)
    {
        file.m_command_line = true;
        const auto resolved = resolve_executable(file.m_executable);

        if (auto match = find_membership(membership, file))
        {
            File& existing = files[*match];
            if (existing.m_description.empty() && !file.m_description.empty())
            {
                existing.m_description = file.m_description;
            }
            register_membership(membership, existing, *match);
            if (resolved && existing.m_command_line) { membership.try_emplace(command_key(*resolved), *match); }
            return;
        }

        if (resolved)
        {
            if (auto it = membership.find(command_key(*resolved)); it != membership.end())
            {
                File& existing = files[it->second];
                if (existing.m_command_line && existing.m_description == file.m_description)
                {
                    // Name the entry after the program file itself ("vim", not "ex" or "rvim")
                    const bool file_is_real = file.m_executable.filename() == resolved->filename();
                    const bool existing_is_real = existing.m_executable.filename() == resolved->filename();
                    if (file_is_real && !existing_is_real)
                    {
                        std::swap(existing.m_name, file.m_name);
                        existing.m_executable = file.m_executable;
                    }
                    if (std::ranges::find(existing.m_keywords, file.m_name) == existing.m_keywords.end())
                    {
                        existing.m_keywords.push_back(file.m_name);
                    }
                    register_membership(membership, file, it->second);
                    register_membership(membership, existing, it->second);
                    return;
                }
            }
        }

        const size_t id = add_file(files, file);
        register_membership(membership, file, id);
        if (resolved) { membership.try_emplace(command_key(*resolved), id); }
    }

    // Assumes the file you are registering is NOT a member already
    static void register_membership(std::unordered_map<std::string, size_t>& membership, const File& file, size_t id)
    {
        for (const auto& term : search_terms(file)) { membership[term] = id; }
    }
};