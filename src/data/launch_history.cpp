#include "src/data/launch_history.hpp"

#include "src/configs.hpp"
#include "src/utils/text_utils.hpp"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <tuple>

namespace
{
QJsonObject to_json(double count, int64_t last)
{ return QJsonObject{{"count", count}, {"last", static_cast<qint64>(last)}}; }
} // namespace

LaunchHistory::LaunchHistory(std::filesystem::path path) : m_path(std::move(path)) { load(); }

std::filesystem::path LaunchHistory::default_path()
{
    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
    return std::filesystem::path(state.toStdString()) / "semantic-launcher" / "history.json";
}

std::string LaunchHistory::normalize(std::string_view query)
{
    std::string out;
    for (char c : text_utils::to_lower(query))
    {
        const bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
        if (!space) { out += c; }
        else if (!out.empty() && out.back() != ' ') { out += ' '; }
    }
    if (!out.empty() && out.back() == ' ') { out.pop_back(); }
    return out;
}

int64_t LaunchHistory::now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

double LaunchHistory::decayed(const Entry& entry, int64_t time)
{
    const double days = static_cast<double>(std::max<int64_t>(time - entry.m_last, 0)) / 86400.0;
    return entry.m_count * std::exp2(-days / configs::HISTORY_HALF_LIFE_DAYS);
}

void LaunchHistory::record(std::string_view query, const std::string& app, int64_t time)
{
    if (app.empty()) { return; }

    Entry& launches = m_apps[app];
    launches = {.m_count = decayed(launches, time) + 1.0, .m_last = time};

    if (const std::string normalized = normalize(query); !normalized.empty())
    {
        auto& picks = m_queries[normalized];
        // The latest choice for a query wins: other apps picked for it before lose half their weight
        for (auto& [other, entry] : picks)
        {
            if (other != app) { entry = {.m_count = decayed(entry, time) * 0.5, .m_last = time}; }
        }
        Entry& pick = picks[app];
        pick = {.m_count = decayed(pick, time) + 1.0, .m_last = time};
    }

    // Drop the least used (query, app) pairs past the cap
    size_t pair_count = 0;
    for (const auto& [q, picks] : m_queries) { pair_count += picks.size(); }
    if (pair_count > configs::HISTORY_MAX_QUERIES)
    {
        std::vector<std::tuple<double, std::string, std::string>> pairs;
        for (const auto& [q, picks] : m_queries)
        {
            for (const auto& [a, entry] : picks) { pairs.emplace_back(decayed(entry, time), q, a); }
        }
        std::ranges::sort(pairs);
        for (size_t i = 0; i < pair_count - configs::HISTORY_MAX_QUERIES; ++i)
        {
            const auto& [count, q, a] = pairs[i];
            auto it = m_queries.find(q);
            it->second.erase(a);
            if (it->second.empty()) { m_queries.erase(it); }
        }
    }

    save();
}

double LaunchHistory::launch_prior(const std::string& app, int64_t time) const
{
    const auto it = m_apps.find(app);
    if (it == m_apps.end()) { return 0.0; }
    return 1.0 - std::exp2(-decayed(it->second, time) / configs::LAUNCH_COUNT_HALF_PRIOR);
}

std::vector<LaunchHistory::Pick> LaunchHistory::related_picks(std::string_view normalized_query, int64_t time) const
{
    std::vector<Pick> out;
    if (normalized_query.empty()) { return out; }
    const auto add = [&](const std::string& query, const std::unordered_map<std::string, Entry>& picks)
    {
        for (const auto& [app, entry] : picks)
        {
            out.push_back({.m_query = query, .m_app = app, .m_count = decayed(entry, time)});
        }
    };

    // Recorded queries the current one is a prefix of (including itself)
    for (auto it = m_queries.lower_bound(normalized_query);
         it != m_queries.end() && it->first.starts_with(normalized_query);
         ++it)
    {
        add(it->first, it->second);
    }
    // Recorded queries that are a prefix of the current one
    for (size_t length = 1; length < normalized_query.size(); ++length)
    {
        if (auto it = m_queries.find(normalized_query.substr(0, length)); it != m_queries.end())
        {
            add(it->first, it->second);
        }
    }
    return out;
}

void LaunchHistory::load()
{
    QFile file(QString::fromStdString(m_path->string()));
    if (!file.open(QIODevice::ReadOnly)) { return; } // No history yet

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const auto read_entry = [](const QJsonValue& value)
    {
        const QJsonObject object = value.toObject();
        return Entry{.m_count = object.value("count").toDouble(),
                     .m_last = static_cast<int64_t>(object.value("last").toInteger())};
    };

    const QJsonObject apps = root.value("apps").toObject();
    for (auto it = apps.begin(); it != apps.end(); ++it) { m_apps[it.key().toStdString()] = read_entry(it.value()); }

    const QJsonObject queries = root.value("queries").toObject();
    for (auto q = queries.begin(); q != queries.end(); ++q)
    {
        auto& picks = m_queries[q.key().toStdString()];
        const QJsonObject apps_for_query = q.value().toObject();
        for (auto a = apps_for_query.begin(); a != apps_for_query.end(); ++a)
        {
            picks[a.key().toStdString()] = read_entry(a.value());
        }
    }
}

void LaunchHistory::save() const
{
    if (!m_path) { return; }

    QJsonObject apps;
    for (const auto& [app, entry] : m_apps)
    {
        apps[QString::fromStdString(app)] = to_json(entry.m_count, entry.m_last);
    }
    QJsonObject queries;
    for (const auto& [query, picks] : m_queries)
    {
        QJsonObject apps_for_query;
        for (const auto& [app, entry] : picks)
        {
            apps_for_query[QString::fromStdString(app)] = to_json(entry.m_count, entry.m_last);
        }
        queries[QString::fromStdString(query)] = apps_for_query;
    }
    const QJsonObject root{{"version", 1}, {"apps", apps}, {"queries", queries}};

    const QString path = QString::fromStdString(m_path->string());
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path); // Writes a temporary file and renames it over the old one on commit
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) < 0 ||
        !file.commit())
    {
        qWarning() << "Could not save launch history to" << path << ":" << file.errorString();
    }
}
