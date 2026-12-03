#pragma once

#include "src/configs.hpp"
#include "src/data/result.hpp"
#include <QProcessEnvironment>

class Launcher
{
public:
    // env: environment given to launched programs. Pass the one from before the launcher modified its own
    // (QT_QPA_PLATFORM etc.), so apps don't inherit settings meant only for the launcher's window.
    explicit Launcher(QProcessEnvironment env);

    void launch(const File& f) const;

private:
    configs::TerminalSetting m_terminal;
    QProcessEnvironment m_env;
};
