#include "src/launcher/launcher.hpp"

#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <stdexcept>

Launcher::Launcher(QProcessEnvironment env) : m_env(std::move(env))
{
    for (const auto& term : configs::TERMINALS)
    {
        if (!QStandardPaths::findExecutable(QString::fromStdString(term.m_name)).isEmpty())
        {
            m_terminal = term;
            return;
        }
    }
    throw std::runtime_error("No terminal found, check configs.hpp");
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
        // The command is passed to sh as positional parameters, so no quoting is needed. Once it exits
        // the terminal stays open in the user's shell so its output can still be read.
        QStringList args;
        for (const auto& flag : m_terminal.m_flags) { args.push_back(QString::fromStdString(flag)); }
        args << "sh" << "-c" << R"("$@"; exec "${SHELL:-sh}")" << "sh";
        args += command;

        process.setProgram(QString::fromStdString(m_terminal.m_name));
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
