#include "src/utils/steam_metadata.hpp"
#include "src/configs.hpp"
#include "src/ranker/fuzzy_match.hpp"
#include "src/utils/text_utils.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstring>
#include <limits>
#include <unordered_set>

namespace
{
constexpr std::string_view RUN_GAME_PREFIX = "steam://rungameid/";

// appinfo.vdf magic numbers: 27 has inline keys, 28 adds a second hash to each record header, 29 moves keys into
// a string table at the end of the file
constexpr uint32_t APPINFO_V27 = 0x07564427;
constexpr uint32_t APPINFO_V28 = 0x07564428;
constexpr uint32_t APPINFO_V29 = 0x07564429;

std::optional<uint32_t> parse_appid(std::string_view text)
{
    uint64_t value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    // Shortcuts to non-Steam games use 64-bit ids, which have no store data
    if (ec != std::errc{} || end != text.data() + text.size() || value > std::numeric_limits<uint32_t>::max())
    {
        return std::nullopt;
    }
    return static_cast<uint32_t>(value);
}

// The appid a file launches, from an argument like steam://rungameid/892970
std::optional<uint32_t> steam_appid(const File& file)
{
    for (const auto& arg : file.m_args)
    {
        if (arg.starts_with(RUN_GAME_PREFIX))
        {
            return parse_appid(std::string_view(arg).substr(RUN_GAME_PREFIX.size()));
        }
    }
    return std::nullopt;
}

std::optional<QByteArray> read_file(const std::filesystem::path& path)
{
    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly)) { return std::nullopt; }
    return file.readAll();
}

// Decodes the HTML entities found in store snippets
std::string decode_entities(std::string_view text)
{
    static const std::unordered_map<std::string_view, std::string_view> named = {
        {"amp", "&"}, {"quot", "\""}, {"apos", "'"}, {"lt", "<"}, {"gt", ">"}, {"nbsp", " "}};

    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        const size_t semi = text[i] == '&' ? text.find(';', i) : std::string_view::npos;
        if (semi == std::string_view::npos || semi - i > 10)
        {
            out += text[i];
            continue;
        }

        const std::string_view name = text.substr(i + 1, semi - i - 1);
        if (auto it = named.find(name); it != named.end()) { out += it->second; }
        else if (name.size() > 1 && name.front() == '#')
        {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            const std::string_view digits = name.substr(hex ? 2 : 1);
            uint32_t code = 0;
            const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
            if (ec != std::errc{} || end != digits.data() + digits.size() || code == 0 || code > 0x10FFFF)
            {
                out += text[i];
                continue;
            }
            const char32_t c = code;
            out += QString::fromUcs4(&c, 1).toStdString();
        }
        else
        {
            out += text[i];
            continue;
        }
        i = semi;
    }
    return out;
}

// Reads the quoted value following key in a text VDF file, resolving its escapes
std::optional<std::string> vdf_value(std::string_view vdf, std::string_view key)
{
    const std::string quoted_key = '"' + std::string(key) + '"';
    size_t pos = vdf.find(quoted_key);
    if (pos == std::string_view::npos) { return std::nullopt; }
    pos += quoted_key.size();
    while (pos < vdf.size() && (vdf[pos] == ' ' || vdf[pos] == '\t')) ++pos;
    if (pos == vdf.size() || vdf[pos] != '"') { return std::nullopt; }

    std::string out;
    for (++pos; pos < vdf.size(); ++pos)
    {
        const char c = vdf[pos];
        if (c == '"') { return out; }
        if (c != '\\' || pos + 1 == vdf.size())
        {
            out += c;
            continue;
        }
        switch (vdf[++pos])
        {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        default: out += vdf[pos]; // \" and \\ .
        }
    }
    return std::nullopt;
}

// Per appid playtime and last played time from localconfig.vdf's .../Steam/apps/<appid> blocks
template <typename Usage>
std::unordered_map<uint32_t, Usage> parse_usage(std::string_view vdf)
{
    const auto equals_lower = [](std::string_view text, std::string_view lower)
    {
        return std::ranges::equal(
            text, lower, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
    };
    const auto to_int = [](std::string_view text)
    {
        int64_t value = 0;
        std::from_chars(text.data(), text.data() + text.size(), value);
        return value;
    };

    std::unordered_map<uint32_t, Usage> usage;
    std::vector<std::string_view> path;  // Keys of the open blocks
    std::optional<std::string_view> key; // A key waiting for its value or block
    for (size_t pos = 0; pos < vdf.size(); ++pos)
    {
        const char c = vdf[pos];
        if (c == '{')
        {
            path.push_back(key.value_or(""));
            key.reset();
        }
        else if (c == '}')
        {
            if (!path.empty()) path.pop_back();
            key.reset();
        }
        else if (c == '"')
        {
            // The values wanted are plain numbers, so escapes only need skipping, not resolving
            const size_t start = pos + 1;
            for (++pos; pos < vdf.size() && vdf[pos] != '"'; ++pos)
            {
                if (vdf[pos] == '\\') ++pos;
            }
            const std::string_view token = vdf.substr(start, std::min(pos, vdf.size()) - start);
            if (!key)
            {
                key = token;
                continue;
            }

            const size_t depth = path.size();
            if (depth >= 3 && equals_lower(path[depth - 3], "steam") && equals_lower(path[depth - 2], "apps"))
            {
                if (const auto appid = parse_appid(path[depth - 1]))
                {
                    if (*key == "Playtime") usage[*appid].m_playtime_minutes = static_cast<uint32_t>(to_int(token));
                    else if (*key == "LastPlayed") usage[*appid].m_last_played = to_int(token);
                }
            }
            key.reset();
        }
    }
    return usage;
}

// Parses JSON that may be several documents back to back: Steam sometimes appends a second array to a library
// cache file instead of rewriting it
std::vector<QJsonDocument> parse_concatenated_json(const QByteArray& data)
{
    std::vector<QJsonDocument> docs;
    qsizetype start = 0;
    while (start < data.size())
    {
        const QByteArray rest = data.mid(start);
        if (rest.trimmed().isEmpty()) { break; }

        QJsonParseError error;
        QJsonDocument doc = QJsonDocument::fromJson(rest, &error);
        qsizetype used = rest.size();
        if (error.error == QJsonParseError::GarbageAtEnd && error.offset > 0)
        {
            used = error.offset;
            doc = QJsonDocument::fromJson(rest.first(used), &error);
        }
        if (error.error != QJsonParseError::NoError) { break; }
        docs.push_back(std::move(doc));
        start += used;
    }
    return docs;
}

// Binary key values, as stored in appinfo.vdf
struct KvNode
{
    std::string m_key;
    std::string m_value; // Leaves only, numbers converted to text
    std::vector<KvNode> m_children;

    const KvNode* child(std::string_view key) const
    {
        auto it = std::ranges::find(m_children, key, &KvNode::m_key);
        return it == m_children.end() ? nullptr : &*it;
    }
};

class KvParser
{
public:
    KvParser(std::string_view data, const std::vector<std::string>* strings) : m_data(data), m_strings(strings) {}

    // Parses key values up to the end marker of the current section
    std::optional<KvNode> parse_section(int depth = 0)
    {
        if (depth > 32) { return std::nullopt; }
        KvNode node;
        while (true)
        {
            const auto type = read<uint8_t>();
            if (!type) { return std::nullopt; }
            if (*type == 0x08 || *type == 0x0B) { return node; } // End of section

            auto key = read_key();
            if (!key) { return std::nullopt; }

            KvNode value;
            switch (*type)
            {
            case 0x00:
            {
                auto section = parse_section(depth + 1);
                if (!section) { return std::nullopt; }
                value = std::move(*section);
                break;
            }
            case 0x01:
            {
                auto text = read_cstring();
                if (!text) { return std::nullopt; }
                value.m_value = *text;
                break;
            }
            case 0x02: // int32
            case 0x04: // pointer
            case 0x06: // colour
            {
                auto number = read<int32_t>();
                if (!number) { return std::nullopt; }
                value.m_value = std::to_string(*number);
                break;
            }
            case 0x03:
            {
                auto number = read<float>();
                if (!number) { return std::nullopt; }
                value.m_value = std::to_string(*number);
                break;
            }
            case 0x05: // UTF-16 string, skipped
                if (!skip_wide_string()) { return std::nullopt; }
                break;
            case 0x07:
            {
                auto number = read<uint64_t>();
                if (!number) { return std::nullopt; }
                value.m_value = std::to_string(*number);
                break;
            }
            case 0x0A:
            {
                auto number = read<int64_t>();
                if (!number) { return std::nullopt; }
                value.m_value = std::to_string(*number);
                break;
            }
            default: return std::nullopt;
            }
            value.m_key = std::move(*key);
            node.m_children.push_back(std::move(value));
        }
    }

private:
    template <typename T>
    std::optional<T> read()
    {
        if (m_data.size() - m_pos < sizeof(T)) { return std::nullopt; }
        T value;
        std::memcpy(&value, m_data.data() + m_pos, sizeof(T)); // The file is little endian, as are Steam's platforms
        m_pos += sizeof(T);
        return value;
    }

    std::optional<std::string> read_cstring()
    {
        const size_t end = m_data.find('\0', m_pos);
        if (end == std::string_view::npos) { return std::nullopt; }
        std::string text(m_data.substr(m_pos, end - m_pos));
        m_pos = end + 1;
        return text;
    }

    bool skip_wide_string()
    {
        for (; m_pos + 1 < m_data.size(); m_pos += 2)
        {
            if (m_data[m_pos] == '\0' && m_data[m_pos + 1] == '\0')
            {
                m_pos += 2;
                return true;
            }
        }
        return false;
    }

    std::optional<std::string> read_key()
    {
        if (!m_strings) { return read_cstring(); }
        const auto index = read<uint32_t>();
        if (!index || *index >= m_strings->size()) { return std::nullopt; }
        return (*m_strings)[*index];
    }

    std::string_view m_data;
    size_t m_pos{0};
    const std::vector<std::string>* m_strings; // v29+ key table, null when keys are inline
};

template <typename T>
std::optional<T> read_at(const QByteArray& data, size_t pos)
{
    if (pos > static_cast<size_t>(data.size()) || static_cast<size_t>(data.size()) - pos < sizeof(T))
    {
        return std::nullopt;
    }
    T value;
    std::memcpy(&value, data.constData() + pos, sizeof(T));
    return value;
}

std::optional<std::filesystem::path> find_steam_root()
{
    const std::filesystem::path home = QDir::homePath().toStdString();
    const std::filesystem::path data =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation).toStdString();
    const std::filesystem::path flatpak = home / ".var/app/com.valvesoftware.Steam";
    for (const auto& candidate : {data / "Steam",
                                  home / ".steam/steam",
                                  home / ".steam/root",
                                  flatpak / ".local/share/Steam",
                                  flatpak / "data/Steam"})
    {
        std::error_code ec;
        if (std::filesystem::exists(candidate / "appcache/appinfo.vdf", ec) ||
            std::filesystem::is_directory(candidate / "userdata", ec))
        {
            return std::filesystem::canonical(candidate, ec);
        }
    }
    return std::nullopt;
}
} // namespace

void SteamMetadata::load()
{
    m_loaded = true;
    m_root = find_steam_root();
    if (!m_root) { return; }

    // Accounts that have logged in on this machine; "0" is a placeholder, not an account
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> users;
    std::error_code ec;
    for (const auto& dir : std::filesystem::directory_iterator(*m_root / "userdata", ec))
    {
        if (!dir.is_directory(ec) || dir.path().filename() == "0") { continue; }
        const auto config = dir.path() / "config/localconfig.vdf";
        const auto modified = std::filesystem::last_write_time(config, ec);
        users.emplace_back(ec ? std::filesystem::file_time_type::min() : modified, dir.path());
    }
    std::ranges::sort(users, std::greater{}, [](const auto& user) { return user.first; });
    for (auto& [time, dir] : users) m_user_dirs.push_back(std::move(dir));

    // Playtime of whoever used Steam last
    if (!m_user_dirs.empty())
    {
        if (const auto vdf = read_file(m_user_dirs.front() / "config/localconfig.vdf"))
        {
            m_usage = parse_usage<Usage>(std::string_view(vdf->constData(), vdf->size()));
        }
    }

    // Tag names, preferring English (what the embedding model reads best) over the client's language
    for (const auto& dir : m_user_dirs)
    {
        const auto vdf = read_file(dir / "config/localconfig.vdf");
        if (!vdf) { continue; }
        const std::string_view text(vdf->constData(), vdf->size());

        auto json = vdf_value(text, "LocalizedTagNames2_english");
        if (!json)
        {
            // Some other language: find the key's full name
            const size_t key = text.find("\"LocalizedTagNames2_");
            const size_t key_end = key == std::string_view::npos ? key : text.find('"', key + 1);
            if (key_end != std::string_view::npos) { json = vdf_value(text, text.substr(key + 1, key_end - key - 1)); }
        }
        if (!json) { continue; }

        const auto tags = QJsonDocument::fromJson(QByteArray::fromStdString(*json)).object().value("tags").toArray();
        for (const auto& tag : tags)
        {
            const QJsonObject object = tag.toObject();
            const int id = object.value("tagid").toInt(-1);
            const std::string name = object.value("name").toString().toStdString();
            if (id >= 0 && !name.empty()) m_tag_names.emplace(static_cast<uint32_t>(id), name);
        }
        if (!m_tag_names.empty()) { break; }
    }

    // Index appinfo.vdf records; tags are only parsed for the games looked up
    if (m_tag_names.empty()) { return; }
    auto appinfo = read_file(*m_root / "appcache/appinfo.vdf");
    if (!appinfo) { return; }
    m_appinfo = std::move(*appinfo);

    const auto magic = read_at<uint32_t>(m_appinfo, 0);
    if (!magic || (*magic != APPINFO_V27 && *magic != APPINFO_V28 && *magic != APPINFO_V29)) { return; }
    m_appinfo_version = *magic;

    size_t pos = 8; // magic, universe
    if (m_appinfo_version >= APPINFO_V29)
    {
        const auto table_offset = read_at<int64_t>(m_appinfo, pos);
        pos += 8;
        auto count = table_offset ? read_at<uint32_t>(m_appinfo, *table_offset) : std::nullopt;
        if (!count) { return; }
        size_t at = *table_offset + 4;
        for (uint32_t i = 0; i < *count; ++i)
        {
            const char* start = m_appinfo.constData() + at;
            const void* end = std::memchr(start, '\0', m_appinfo.size() - at);
            if (!end) { return; }
            m_appinfo_strings.emplace_back(start, static_cast<const char*>(end));
            at += m_appinfo_strings.back().size() + 1;
        }
    }

    // Record: appid, size, then size bytes of header + key values. The list ends with appid 0.
    const size_t header = m_appinfo_version == APPINFO_V27 ? 40 : 60;
    while (true)
    {
        const auto appid = read_at<uint32_t>(m_appinfo, pos);
        const auto size = read_at<uint32_t>(m_appinfo, pos + 4);
        if (!appid || *appid == 0 || !size) { break; }
        const size_t start = pos + 8;
        if (*size < header || start + *size > static_cast<size_t>(m_appinfo.size())) { break; }
        m_appinfo_records.emplace(*appid, std::string_view(m_appinfo.constData() + start + header, *size - header));
        pos = start + *size;
    }
}

std::string SteamMetadata::snippet(uint32_t appid) const
{
    for (const auto& dir : m_user_dirs)
    {
        const auto data = read_file(dir / "config/librarycache" / (std::to_string(appid) + ".json"));
        if (!data) { continue; }

        // An array of [section name, {version, data}] pairs. A document Steam appended later can be a lone pair.
        for (const auto& doc : parse_concatenated_json(*data))
        {
            const QJsonArray array = doc.array();
            const QJsonArray sections = array.at(0).isString() ? QJsonArray{array} : array;
            for (const auto& section : sections)
            {
                const QJsonArray pair = section.toArray();
                if (pair.at(0).toString() != "descriptions") { continue; }
                const QString text = pair.at(1).toObject().value("data").toObject().value("strSnippet").toString();
                if (!text.trimmed().isEmpty()) { return decode_entities(text.trimmed().toStdString()); }
            }
        }
    }
    return {};
}

SteamMetadata::AppInfo SteamMetadata::app_info(uint32_t appid) const
{
    AppInfo info;
    auto it = m_appinfo_records.find(appid);
    if (it == m_appinfo_records.end()) { return info; }

    KvParser parser(it->second, m_appinfo_version >= APPINFO_V29 ? &m_appinfo_strings : nullptr);
    const auto root = parser.parse_section();
    if (!root) { return info; }

    const KvNode* common = root->child("appinfo");
    common = common ? common->child("common") : nullptr;
    if (!common) { return info; }

    if (const KvNode* parent = common->child("parent")) { info.m_parent = parse_appid(parent->m_value); }

    const KvNode* store_tags = common->child("store_tags");
    if (!store_tags) { return info; }

    // Keyed "0", "1", ... in order of votes
    std::vector<std::pair<uint32_t, uint32_t>> ordered; // rank, tag id
    for (const KvNode& tag : store_tags->m_children)
    {
        const auto rank_number = parse_appid(tag.m_key);
        const auto id_number = parse_appid(tag.m_value);
        if (rank_number && id_number) ordered.emplace_back(*rank_number, *id_number);
    }
    std::ranges::sort(ordered);

    for (const auto& [rank, id] : ordered)
    {
        if (auto name = m_tag_names.find(id); name != m_tag_names.end()) info.m_tags.push_back(name->second);
    }
    return info;
}

void SteamMetadata::enrich(File& file)
{
    const auto appid = steam_appid(file);
    if (!appid) { return; }
    if (!m_loaded) { load(); }
    if (!m_root) { return; }

    if (const auto usage = m_usage.find(*appid); usage != m_usage.end())
    {
        file.m_playtime_minutes = usage->second.m_playtime_minutes;
        file.m_last_played = usage->second.m_last_played;
    }

    // Demos have no tags and often no snippet of their own: borrow the full game's
    AppInfo info = app_info(*appid);
    const AppInfo parent = info.m_parent ? app_info(*info.m_parent) : AppInfo{};
    if (info.m_tags.empty()) { info.m_tags = parent.m_tags; }

    // Store tags are keywords in all but name
    const auto keyword_count = static_cast<std::ptrdiff_t>(std::min(info.m_tags.size(), configs::STEAM_MAX_TAGS));
    file.m_keywords.insert(file.m_keywords.end(), info.m_tags.begin(), info.m_tags.begin() + keyword_count);

    std::string description = snippet(*appid);
    if (description.empty() && info.m_parent) { description = snippet(*info.m_parent); }
    if (description.empty()) { description = file.m_description; }

    // Skip tags whose words are all already in the description or an earlier tag (e.g. "Roguelike" when the
    // snippet says "roguelike deckbuilder", or "Survival" after "Open World Survival Craft")
    const auto words_of = [](std::string_view text) { return fuzzy_match::split_words(text_utils::to_lower(text)); };
    std::unordered_set<std::string> seen;
    for (auto& word : words_of(description)) seen.insert(std::move(word));

    std::string tag_list;
    size_t tag_count = 0;
    for (const auto& tag : info.m_tags)
    {
        if (tag_count == configs::STEAM_MAX_TAGS) { break; }
        const auto words = words_of(tag);
        if (std::ranges::all_of(words, [&](const std::string& word) { return seen.contains(word); })) { continue; }
        seen.insert(words.begin(), words.end());

        tag_list += tag_count++ == 0 ? "Tags: " : ", ";
        tag_list += tag;
    }

    if (!tag_list.empty()) { description += description.empty() ? tag_list : ' ' + tag_list; }
    if (!description.empty()) { file.m_description = std::move(description); }
}
