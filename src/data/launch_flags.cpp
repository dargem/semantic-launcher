#include "src/data/launch_flags.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

LaunchFlags::LaunchFlags(std::filesystem::path path) : m_path(std::move(path)) { load(); }

std::filesystem::path LaunchFlags::default_path()
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return std::filesystem::path(config.toStdString()) / "hunch" / "flags.json";
}

const LaunchFlags::Changes* LaunchFlags::find(const std::string& app) const
{
    const auto it = m_apps.find(app);
    return it != m_apps.end() ? &it->second : nullptr;
}

std::string LaunchFlags::get(const std::string& app) const
{
    const Changes* changes = find(app);
    return changes ? changes->m_added : std::string{};
}

void LaunchFlags::set(const std::string& app, const std::string& flags)
{
    if (app.empty()) { return; }
    const std::string trimmed = QString::fromStdString(flags).trimmed().toStdString();
    if (get(app) == trimmed) { return; }
    m_apps[app].m_added = trimmed;
    changed(app);
}

bool LaunchFlags::is_removed(const std::string& app, const std::string& arg) const
{
    const Changes* changes = find(app);
    return changes && std::ranges::contains(changes->m_removed, arg);
}

void LaunchFlags::set_removed(const std::string& app, const std::string& arg, bool removed)
{
    if (app.empty() || is_removed(app, arg) == removed) { return; }
    auto& list = m_apps[app].m_removed;
    if (removed) { list.push_back(arg); }
    else
    {
        std::erase(list, arg);
    }
    changed(app);
}

std::vector<std::string> LaunchFlags::apply(const std::string& app, const std::vector<std::string>& args) const
{
    const Changes* changes = find(app);
    if (!changes) { return args; }

    std::vector<std::string> out;
    for (const auto& arg : args)
    {
        if (!std::ranges::contains(changes->m_removed, arg)) { out.push_back(arg); }
    }
    for (const QString& flag : QProcess::splitCommand(QString::fromStdString(changes->m_added)))
    {
        out.push_back(flag.toStdString());
    }
    return out;
}

void LaunchFlags::changed(const std::string& app)
{
    if (const auto it = m_apps.find(app); it != m_apps.end() && it->second.empty()) { m_apps.erase(it); }
    save();
}

void LaunchFlags::load()
{
    QFile file(QString::fromStdString(m_path->string()));
    if (!file.open(QIODevice::ReadOnly)) { return; } // None saved yet

    const QJsonObject apps = QJsonDocument::fromJson(file.readAll()).object().value("apps").toObject();
    for (auto it = apps.begin(); it != apps.end(); ++it)
    {
        Changes changes;
        if (it.value().isString()) { changes.m_added = it.value().toString().trimmed().toStdString(); } // Version 1
        else
        {
            const QJsonObject object = it.value().toObject();
            changes.m_added = object.value("add").toString().trimmed().toStdString();
            for (const auto& arg : object.value("remove").toArray())
            {
                changes.m_removed.push_back(arg.toString().toStdString());
            }
        }
        if (!changes.empty()) { m_apps[it.key().toStdString()] = std::move(changes); }
    }
}

void LaunchFlags::save() const
{
    if (!m_path) { return; }

    QJsonObject apps;
    for (const auto& [app, changes] : m_apps)
    {
        QJsonObject object;
        if (!changes.m_added.empty()) { object["add"] = QString::fromStdString(changes.m_added); }
        if (!changes.m_removed.empty())
        {
            QJsonArray removed;
            for (const auto& arg : changes.m_removed) { removed.append(QString::fromStdString(arg)); }
            object["remove"] = removed;
        }
        apps[QString::fromStdString(app)] = object;
    }
    const QJsonObject root{{"version", 2}, {"apps", apps}};

    const QString path = QString::fromStdString(m_path->string());
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path); // Writes a temporary file and renames it over the old one on commit
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 ||
        !file.commit())
    {
        qWarning() << "Could not save launch flags to" << path << ":" << file.errorString();
    }
}
