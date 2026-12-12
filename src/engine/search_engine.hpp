#pragma once
#include "src/data/database.hpp"
#include "src/data/launch_flags.hpp"
#include "src/data/launch_history.hpp"
#include "src/data/result.hpp"
#include "src/launcher/launcher.hpp"
#include <QAbstractListModel>
#include <QObject>
#include <QThread>
#include <QVariantList>
#include <memory>

class SearchResultModel : public QAbstractListModel
{
    Q_OBJECT
public:
    // Roles keep Qt's camelcase naming rather than this projects screaming snake case
    // NOLINTBEGIN(readability-identifier-naming)
    enum Roles
    {
        NameRole = Qt::UserRole + 1,
        IconRole,
        ExecRole,
        ScoreRole,
        DescriptionRole,
        IsTerminalRole,
        ArgsRole,
        BreakdownRole,
        IsCalculatorRole,
        FlagsRole,
        DefaultArgsRole
    };
    // NOLINTEND(readability-identifier-naming)

    // flags: the user's extra launch flags shown per row; must outlive the model
    explicit SearchResultModel(const LaunchFlags& flags) : m_flags(flags) {}

    int rowCount(const QModelIndex& = QModelIndex()) const override { return m_results.size(); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void set_results(const QList<Result>& results);
    // Re-reads the launch changes of the rows showing app
    void flags_changed(const std::string& app);

    Result get_result(int index) const
    {
        if (index >= 0 && index < m_results.size()) { return m_results[index]; }
        return Result{};
    }

private:
    const LaunchFlags& m_flags;
    QList<Result> m_results;
};

class SearchEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(SearchResultModel* results READ results CONSTANT)
    Q_PROPERTY(QVariantList rankers READ rankers NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList aggregators READ aggregators NOTIFY settingsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int fileCount READ file_count NOTIFY busyChanged)
public:
    // Loads the rankers (including the embedding model) here, then indexes on a worker thread: busy() is true
    // and searches wait until indexing finishes
    explicit SearchEngine(Launcher launcher, QObject* parent = nullptr);
    ~SearchEngine() override;

    Q_INVOKABLE void search(const QString& query); // gets called from QML on every keystroke
    Q_INVOKABLE void launch(int index);            // gets called on Enter / click; copies a calculator result
    // Saves extra flags appended to the launch command of the app at index, kept across restarts. Empty clears them.
    Q_INVOKABLE void setFlags(int index, const QString& flags);
    // Leaves one of the app's own arguments out of its launch command, or puts it back; kept across restarts
    Q_INVOKABLE void setArgRemoved(int index, const QString& arg, bool removed);

    // Re-runs the last query immediately
    Q_INVOKABLE void setRankerEnabled(int index, bool enabled);
    // Re-aggregates on a worker thread; searches are paused (busy) until it finishes
    Q_INVOKABLE void setAggregatorEnabled(int index, bool enabled);

    SearchResultModel* results() { return &m_model; }
    QVariantList rankers() const;
    QVariantList aggregators() const;
    bool busy() const { return m_worker != nullptr; }
    int file_count() const { return busy() ? 0 : static_cast<int>(m_database.file_count()); }

signals:
    void settingsChanged();
    void busyChanged();

private:
    void run_query();

    // Re-aggregates the database on m_worker, then re-runs the last query
    void start_reaggregation();

    LaunchFlags m_flags; // Before m_model, which reads it
    SearchResultModel m_model;
    std::shared_ptr<LaunchHistory> m_history; // Before m_database, whose history ranker reads it
    Database m_database;
    Launcher m_launcher;
    QString m_last_query;
    QThread* m_worker{nullptr}; // Non-null while (re-)indexing; owns m_database until it finishes
};
