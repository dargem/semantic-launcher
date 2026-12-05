#include "src/launcher/launcher.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QtLogging>
#include <algorithm>

Launcher::Launcher(QProcessEnvironment env) : m_env(std::move(env))
{
    // Not fatal: only apps that need a terminal can't be launched
    if (!find_terminal())
    {
        qWarning("No terminal emulator found: terminal apps can't be launched. Set $TERMINAL, or add yours to "
                 "configs::TERMINALS.");
    }
}

std::optional<configs::TerminalSetting> Launcher::find_terminal() const
{
    const auto find_executable = [this](const QString& name)
    { return QStandardPaths::findExecutable(name, m_env.value("PATH").split(':', Qt::SkipEmptyParts)); };

    // $TERMINAL may carry its own arguments ("wezterm start --always-new-process")
    const QStringList from_env = QProcess::splitCommand(m_env.value("TERMINAL"));
    if (!from_env.isEmpty() && !find_executable(from_env.front()).isEmpty())
    {
        const std::string name = QFileInfo(from_env.front()).fileName().toStdString();
        const auto known = std::ranges::find(configs::TERMINALS, name, &configs::TerminalSetting::m_name);

        configs::TerminalSetting terminal{.m_name = from_env.front().toStdString(), .m_flags = {}};
        for (qsizetype i = 1; i < from_env.size(); ++i) { terminal.m_flags.push_back(from_env[i].toStdString()); }
        const auto& flags = known != configs::TERMINALS.end() ? known->m_flags : configs::UNKNOWN_TERMINAL_FLAGS;
        terminal.m_flags.insert(terminal.m_flags.end(), flags.begin(), flags.end());
        return terminal;
    }

    for (const auto& terminal : configs::TERMINALS)
    {
        if (!find_executable(QString::fromStdString(terminal.m_name)).isEmpty()) return terminal;
    }
    return std::nullopt;
}

void Launcher::launch(const File& f) const
{
    QStringList command{QString::fromStdString(f.m_executable.string())};
    for (const auto& arg : f.m_args) { command.push_back(QString::fromStdString(arg)); }

    QProcess process;
    process.setProcessEnvironment(m_env);

    switch (f.m_launch_type)
    {
    case LaunchType::TERMINAL:
    {
        const auto terminal = find_terminal();
        if (!terminal)
        {
            qWarning("Can't launch %s: no terminal emulator found", f.m_name.c_str());
            return;
        }

        // The command is passed to sh as positional parameters, so no quoting is needed. Once it exits
        // the terminal stays open in the user's shell so its output can still be read.
        QStringList args;
        for (const auto& flag : terminal->m_flags) { args.push_back(QString::fromStdString(flag)); }
        args << "sh" << "-c" << R"("$@"; exec "${SHELL:-sh}")" << "sh";
        args += command;

        process.setProgram(QString::fromStdString(terminal->m_name));
        process.setArguments(args);
        break;
    }
    case LaunchType::DIRECT:
    {
        process.setProgram(command.takeFirst());
        process.setArguments(command);
        break;
    }
    }
    process.startDetached();
}
