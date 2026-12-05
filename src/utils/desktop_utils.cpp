#include "src/utils/desktop_utils.hpp"
#include <QStandardPaths>
#include <QString>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Parser for the Desktop Entry Specification. QSettings can't be used: its INI parser strips double
// quotes (and the spaces around them) and treats commas as list separators, which corrupts Exec lines.
namespace
{
using Entry = std::unordered_map<std::string, std::string>;

std::string_view trim(std::string_view s)
{
    const auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
    while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
    return s;
}

// Reads the raw (still escaped) key/value pairs of the [Desktop Entry] group
std::optional<Entry> read_desktop_group(const QFileInfo& desktop_file)
{
    std::ifstream in(desktop_file.filePath().toStdString());
    if (!in) { return std::nullopt; }

    Entry entry;
    bool in_group = false;
    std::string line;
    while (std::getline(in, line))
    {
        const std::string_view view = trim(line);
        if (view.empty() || view.front() == '#') { continue; }
        if (view.front() == '[')
        {
            if (in_group) { break; } // Desktop Entry group finished
            in_group = view == "[Desktop Entry]";
            continue;
        }
        if (!in_group) { continue; }

        const size_t eq = view.find('=');
        if (eq == std::string_view::npos) { continue; }
        // Keep the first occurrence of a key
        entry.try_emplace(std::string(trim(view.substr(0, eq))), std::string(trim(view.substr(eq + 1))));
    }
    if (entry.empty()) { return std::nullopt; }
    return entry;
}

// Resolves the escape sequences allowed in string values: \s \n \t \r \\ (and \; inside lists)
std::string unescape(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] != '\\' || i + 1 == raw.size())
        {
            out += raw[i];
            continue;
        }
        switch (raw[++i])
        {
        case 's': out += ' '; break;
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case '\\': out += '\\'; break;
        case ';': out += ';'; break;
        default: out += '\\'; out += raw[i];
        }
    }
    return out;
}

std::string get_string(const Entry& entry, const std::string& key)
{
    auto it = entry.find(key);
    return it == entry.end() ? std::string{} : unescape(it->second);
}

bool get_bool(const Entry& entry, const std::string& key)
{
    const std::string value = get_string(entry, key);
    return value == "true" || value == "1"; // "1" isn't in the spec but older files use it
}

// Splits a list value on unescaped ';'
std::vector<std::string> get_list(const Entry& entry, const std::string& key)
{
    std::vector<std::string> items;
    auto it = entry.find(key);
    if (it == entry.end()) { return items; }

    const std::string& raw = it->second;
    std::string current;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == '\\' && i + 1 < raw.size())
        {
            current += raw[i];
            current += raw[++i];
        }
        else if (raw[i] == ';')
        {
            if (!current.empty()) items.push_back(unescape(current));
            current.clear();
        }
        else
        {
            current += raw[i];
        }
    }
    if (!current.empty()) items.push_back(unescape(current));
    return items;
}

// Splits an (already unescaped) Exec value into arguments, following the spec's quoting rules:
// arguments containing reserved characters are wrapped in double quotes, inside which \" \` \$ \\ are escapes
std::vector<std::string> split_exec(std::string_view exec)
{
    std::vector<std::string> args;
    std::string current;
    bool in_arg = false;
    bool quoted = false;

    for (size_t i = 0; i < exec.size(); ++i)
    {
        const char c = exec[i];
        if (quoted)
        {
            if (c == '\\' && i + 1 < exec.size() && std::string_view("\"`$\\").contains(exec[i + 1]))
            {
                current += exec[++i];
            }
            else if (c == '"') { quoted = false; }
            else
            {
                current += c;
            }
        }
        else if (c == ' ' || c == '\t')
        {
            if (in_arg) args.push_back(std::move(current));
            current.clear();
            in_arg = false;
        }
        else if (c == '"')
        {
            quoted = true;
            in_arg = true;
        }
        else
        {
            current += c;
            in_arg = true;
        }
    }
    if (in_arg) args.push_back(std::move(current));
    return args;
}

// Expands field codes. The launcher never passes files/URLs, so %f %F %u %U expand to nothing, as do the
// deprecated codes. An argument consisting only of field codes that expand to nothing is dropped.
std::vector<std::string> expand_field_codes(const std::vector<std::string>& args,
                                            const std::string& name,
                                            const std::string& icon,
                                            const std::string& desktop_path)
{
    std::vector<std::string> out;
    for (const auto& arg : args)
    {
        if (arg == "%i")
        {
            if (!icon.empty())
            {
                out.push_back("--icon");
                out.push_back(icon);
            }
            continue;
        }

        std::string expanded;
        bool had_code = false;
        for (size_t i = 0; i < arg.size(); ++i)
        {
            if (arg[i] != '%' || i + 1 == arg.size())
            {
                expanded += arg[i];
                continue;
            }
            switch (arg[++i])
            {
            case '%': expanded += '%'; break;
            case 'c': expanded += name; break;
            case 'k': expanded += desktop_path; break;
            default: had_code = true; break; // %f %F %u %U %i %d %D %n %N %v %m
            }
        }
        if (expanded.empty() && had_code) { continue; }
        out.push_back(std::move(expanded));
    }
    return out;
}

// Whether OnlyShowIn / NotShowIn allow the entry in the current desktop ($XDG_CURRENT_DESKTOP)
bool shown_in_current_desktop(const Entry& entry)
{
    const auto only_show_in = get_list(entry, "OnlyShowIn");
    const auto not_show_in = get_list(entry, "NotShowIn");
    if (only_show_in.empty() && not_show_in.empty()) { return true; }

    std::vector<std::string> desktops;
    if (const char* env = std::getenv("XDG_CURRENT_DESKTOP"))
    {
        std::string_view rest{env};
        while (!rest.empty())
        {
            const size_t sep = rest.find(':');
            if (sep != 0) desktops.emplace_back(rest.substr(0, sep));
            rest = sep == std::string_view::npos ? std::string_view{} : rest.substr(sep + 1);
        }
    }

    const auto intersects = [&](const std::vector<std::string>& list)
    { return std::ranges::any_of(list, [&](const std::string& d) { return std::ranges::contains(desktops, d); }); };

    if (intersects(not_show_in)) { return false; }
    return only_show_in.empty() || intersects(only_show_in);
}

bool try_exec_available(const std::string& try_exec)
{
    if (try_exec.empty()) { return true; }
    if (try_exec.front() == '/') { return QFileInfo(QString::fromStdString(try_exec)).isExecutable(); }
    return !QStandardPaths::findExecutable(QString::fromStdString(try_exec)).isEmpty();
}
} // namespace

std::optional<File> DesktopUtils::load_entry(const QFileInfo& desktop_file, bool check_try_exec)
{
    const auto entry_opt = read_desktop_group(desktop_file);
    if (!entry_opt) { return std::nullopt; }
    const Entry& entry = *entry_opt;

    const std::string type = get_string(entry, "Type");
    if (!type.empty() && type != "Application") { return std::nullopt; } // Links and directories

    if (get_bool(entry, "Hidden") || get_bool(entry, "NoDisplay") || get_bool(entry, "X-AppStream-Ignore"))
    {
        return std::nullopt;
    }
    if (!shown_in_current_desktop(entry)) { return std::nullopt; }
    if (check_try_exec && !try_exec_available(get_string(entry, "TryExec"))) { return std::nullopt; }

    const std::string name = get_string(entry, "Name");
    const std::string icon = get_string(entry, "Icon");
    std::string comment = get_string(entry, "Comment");
    if (comment == "Play this game on Steam") comment = ""; // Steam sets description as this default texts

    std::vector<std::string> args = expand_field_codes(
        split_exec(get_string(entry, "Exec")), name, icon, desktop_file.absoluteFilePath().toStdString());
    if (args.empty() || args.front() == "/usr/bin/false") { return std::nullopt; }

    const std::filesystem::path exec_path = args.front();
    args.erase(args.begin());

    const LaunchType launch_type = get_bool(entry, "Terminal") ? LaunchType::TERMINAL : LaunchType::DIRECT;

    // GenericName ("Web Browser") says what kind of app it is, which is what a keyword search is after
    std::vector<std::string> keywords = get_list(entry, "Keywords");
    if (std::string generic_name = get_string(entry, "GenericName"); !generic_name.empty())
    {
        keywords.insert(keywords.begin(), std::move(generic_name));
    }

    std::optional<std::filesystem::path> icon_path;
    if (!icon.empty()) { icon_path = std::filesystem::path(icon); }

    return File{.m_name = name,
                .m_executable = exec_path,
                .m_args = std::move(args),
                .m_description = comment,
                .m_keywords = std::move(keywords),
                .m_launch_type = launch_type,
                .m_icon = icon_path};
}
