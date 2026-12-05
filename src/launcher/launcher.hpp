#pragma once

#include "src/configs.hpp"
#include "src/data/result.hpp"
#include <QProcessEnvironment>
#include <optional>

class Launcher
{
public:
    // env: environment given to launched programs. Pass the one from before the launcher modified its own
    // (QT_QPA_PLATFORM etc.), so apps don't inherit settings meant only for the launcher's window.
    explicit Launcher(QProcessEnvironment env);

    void launch(const File& f) const;

    // The terminal terminal apps open in: $TERMINAL if set and found, else the first of configs::TERMINALS on
    // $PATH. Looked up on each launch, so a terminal installed while the daemon runs is picked up.
    std::optional<configs::TerminalSetting> find_terminal() const;

private:
    QProcessEnvironment m_env;
};
