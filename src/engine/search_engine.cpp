#include "src/engine/search_engine.hpp"
#include "src/calculator/calculator.hpp"
#include "src/engine/defaults.hpp"
#include <QClipboard>
#include <QGuiApplication>
#include <QProcess>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <fcntl.h>
#include <memory>
#include <stdexcept>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

SearchEngine::SearchEngine(Launcher launcher, QObject* parent)
    : QObject(parent),
      m_flags(LaunchFlags::default_path()),
      m_model(m_flags),
      m_history(std::make_shared<LaunchHistory>(LaunchHistory::default_path())),
      m_database(make_default_rankers(m_history), make_default_aggregators()),
      m_launcher(launcher)
{ start_reaggregation(); }

SearchEngine::~SearchEngine()
{
    if (m_worker) { m_worker->wait(); }
}

QVariantList SearchEngine::rankers() const
{
    QVariantList list;
    for (const auto& wr : m_database.rankers())
    {
        list.append(QVariantMap{
            {"name", QString::fromUtf8(wr.m_ranker->name())}, {"enabled", wr.m_enabled}, {"weight", wr.m_weight}});
    }
    return list;
}

QVariantList SearchEngine::aggregators() const
{
    QVariantList list;
    for (const auto& ta : m_database.aggregators())
    {
        list.append(QVariantMap{{"name", QString::fromUtf8(ta.m_aggregator->name())},
                                {"enabled", ta.m_enabled},
                                {"available", ta.m_aggregator->check_applicable()}});
    }
    return list;
}

void SearchEngine::setRankerEnabled(int index, bool enabled)
{
    if (busy() || index < 0) { return; }
    m_database.set_ranker_enabled(static_cast<size_t>(index), enabled);
    emit settingsChanged();
    run_query();
}

void SearchEngine::setAggregatorEnabled(int index, bool enabled)
{
    if (busy() || index < 0) { return; }
    m_database.set_aggregator_enabled(static_cast<size_t>(index), enabled);
    emit settingsChanged();
    start_reaggregation();
}

void SearchEngine::start_reaggregation()
{
    m_worker = QThread::create([this] { m_database.reaggregate(); });
    connect(m_worker,
            &QThread::finished,
            this,
            [this]
            {
                m_worker->deleteLater();
                m_worker = nullptr;
                emit busyChanged();
                run_query();
            });
    emit busyChanged();
    m_worker->start();
}

QVariant SearchResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_results.size()) { return {}; }
    const auto& e = m_results[index.row()];

    switch (role)
    {
    case NameRole: return QString::fromStdString(e.m_file.m_name);
    case IconRole: return e.m_file.m_icon.has_value() ? QString::fromStdString(e.m_file.m_icon->string()) : QString("");
    case ExecRole: return QString::fromStdString(e.m_file.m_executable.string());
    case ScoreRole: return e.m_score;
    case DescriptionRole: return QString::fromStdString(e.m_file.m_description);
    case IsTerminalRole: return e.m_file.m_launch_type == LaunchType::TERMINAL;
    case IsCalculatorRole: return e.m_kind == ResultKind::CALCULATOR;
    case FlagsRole:
        return e.m_kind == ResultKind::APP ? QString::fromStdString(m_flags.get(e.m_file.m_name)) : QString();
    case DefaultArgsRole:
    {
        // The app's own arguments, each with whether the user left it out
        QVariantList list;
        if (e.m_kind != ResultKind::APP) { return list; }
        for (const auto& arg : e.m_file.m_args)
        {
            list.append(QVariantMap{{"arg", QString::fromStdString(arg)},
                                    {"removed", m_flags.is_removed(e.m_file.m_name, arg)}});
        }
        return list;
    }
    case ArgsRole:
    {
        // The arguments it launches with. Display only: quote arguments containing spaces so the split stays visible
        QStringList args;
        for (const auto& arg : m_flags.apply(e.m_file.m_name, e.m_file.m_args))
        {
            const QString q = QString::fromStdString(arg);
            args.push_back(q.contains(' ') || q.isEmpty() ? '"' + q + '"' : q);
        }
        return args.join(' ');
    }
    case BreakdownRole:
    {
        QVariantList list;
        for (const auto& c : e.m_breakdown)
        {
            QVariantMap entry{{"ranker", QString::fromStdString(c.m_ranker)},
                              {"weight", c.m_weight},
                              {"enabled", c.m_enabled},
                              {"matched", c.m_raw_score.has_value()},
                              {"score", c.m_raw_score.value_or(0.0)},
                              {"contribution", c.m_contribution}};
            list.append(entry);
        }
        return list;
    }
    }

    // Qt may ask for roles we don't provide (e.g. DisplayRole for accessibility)
    return {};
}

QHash<int, QByteArray> SearchResultModel::roleNames() const
{
    return {{NameRole, "name"},
            {IconRole, "icon"},
            {ExecRole, "execPath"},
            {ScoreRole, "score"},
            {DescriptionRole, "description"},
            {IsTerminalRole, "isTerminal"},
            {ArgsRole, "args"},
            {BreakdownRole, "breakdown"},
            {IsCalculatorRole, "isCalculator"},
            {FlagsRole, "flags"},
            {DefaultArgsRole, "defaultArgs"}};
}

void SearchResultModel::set_results(const QList<Result>& results)
{
    size_t old_size = m_results.size();
    size_t new_size = results.size();

    // Trim excess if new is smaller
    if (new_size < old_size)
    {
        beginRemoveRows(QModelIndex(), new_size, old_size - 1);
        m_results = m_results.mid(0, new_size);
        endRemoveRows();
    }

    // Fill in with new data
    size_t common_size = std::min(old_size, new_size);
    if (common_size > 0)
    {
        for (size_t i = 0; i < common_size; ++i) { m_results[i] = results[i]; }
        emit dataChanged(index(0), index(common_size - 1));
    }

    // Insert new rows if the new list is larger
    if (new_size > old_size)
    {
        beginInsertRows(QModelIndex(), old_size, new_size - 1);
        for (size_t i = old_size; i < new_size; ++i) { m_results.append(results[i]); }
        endInsertRows();
    }
}

void SearchResultModel::flags_changed(const std::string& app)
{
    for (qsizetype row = 0; row < m_results.size(); ++row)
    {
        if (m_results[row].m_kind == ResultKind::APP && m_results[row].m_file.m_name == app)
        {
            emit dataChanged(index(row), index(row), {FlagsRole, ArgsRole, DefaultArgsRole});
        }
    }
}

Q_INVOKABLE void SearchEngine::search(const QString& query)
{
    m_last_query = query;
    run_query();
}

void SearchEngine::run_query()
{
    if (m_last_query.isEmpty())
    {
        m_model.set_results(QList<Result>());
        return;
    }

    const std::string query = m_last_query.toStdString();
    QList<Result> results;

    // A calculation goes above the apps. It needs no index, so it's shown while indexing too.
    if (const auto value = calculator::calculate(query))
    {
        const std::string expression = query.starts_with('=') ? query.substr(1) : query;
        results.push_back(Result{.m_file = File{.m_name = *value,
                                                .m_description = expression + "  ·  Enter to copy",
                                                .m_icon = std::filesystem::path("accessories-calculator")},
                                 .m_kind = ResultKind::CALCULATOR,
                                 .m_score = 1.0f});
    }

    if (busy())
    {
        // The database is being rebuilt on the worker thread: the apps already shown stay (dimmed) until the query
        // is re-run once it finishes
        for (int row = 0; row < m_model.rowCount(); ++row)
        {
            Result shown = m_model.get_result(row);
            if (shown.m_kind == ResultKind::APP) { results.push_back(std::move(shown)); }
        }
    }
    else
    {
        for (auto& result : m_database.get_best(query, 7)) { results.push_back(std::move(result)); }
    }

    m_model.set_results(results);
}

// Launching result of that index
Q_INVOKABLE void SearchEngine::launch(int index)
{
    Result result = m_model.get_result(index);
    if (result.m_kind == ResultKind::CALCULATOR)
    {
        // The daemon keeps running, so the clipboard keeps the text after the window hides
        QGuiApplication::clipboard()->setText(QString::fromStdString(result.m_file.m_name));
        return;
    }
    if (result.m_file.m_executable.empty()) { return; }

    // Without the arguments the user removed, and with their flags after the app's own
    result.m_file.m_args = m_flags.apply(result.m_file.m_name, result.m_file.m_args);
    m_launcher.launch(result.m_file);
    // Remembered for next time; results now on screen keep their scores until the next search
    m_history->record(m_last_query.toStdString(), result.m_file.m_name);
}

Q_INVOKABLE void SearchEngine::setFlags(int index, const QString& flags)
{
    const Result result = m_model.get_result(index);
    if (result.m_kind != ResultKind::APP || result.m_file.m_name.empty()) { return; }
    m_flags.set(result.m_file.m_name, flags.toStdString());
    m_model.flags_changed(result.m_file.m_name);
}

Q_INVOKABLE void SearchEngine::setArgRemoved(int index, const QString& arg, bool removed)
{
    const Result result = m_model.get_result(index);
    if (result.m_kind != ResultKind::APP || result.m_file.m_name.empty()) { return; }
    m_flags.set_removed(result.m_file.m_name, arg.toStdString(), removed);
    m_model.flags_changed(result.m_file.m_name);
}
