#include <LayerShellQt/window.h>
#include <QGuiApplication>
#include <QProcessEnvironment>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QRegion>
#include <QSocketNotifier>
#include <QTimer>
#include <QWindow>
#include <QtCore/qglobal.h>

#include <filesystem>
#include <string_view>

#include <csignal>
#include <iostream>
#include <optional>
#include <sys/socket.h>
#include <unistd.h>

#include "src/daemon/ipc.hpp"
#include "src/engine/search_engine.hpp"
#include "src/eval/evaluate.hpp"

static int sig_fd[2];

static void signal_handler(int sig)
{
    char a = static_cast<char>(sig);
    ::write(sig_fd[0], &a, sizeof(a));
}

static void setup_signals(QObject* parent, std::function<void()> on_toggle)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sig_fd)) return;

    auto* sn = new QSocketNotifier(sig_fd[1], QSocketNotifier::Read, parent);
    QObject::connect(sn,
                     &QSocketNotifier::activated,
                     [on_toggle]()
                     {
                         char sig = 0;
                         if (::read(sig_fd[1], &sig, sizeof(sig)) > 0)
                         {
                             if (sig == SIGUSR1) on_toggle();
                             else if (sig == SIGINT || sig == SIGTERM) QGuiApplication::exit(0);
                         }
                     });

    struct sigaction sa{};
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    sigaction(SIGUSR1, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

static void print_usage(const char* prog)
{
    std::cout
        << "Usage: " << prog << " [options]\n\n"
        << "Options:\n"
        << "  -d, --daemon     Run as background daemon (UI starts hidden)\n"
        << "  -t, --toggle     Toggle launcher UI on running daemon\n"
        << "      --show       Show launcher UI on running daemon\n"
        << "      --hide       Hide launcher UI on running daemon\n"
        << "  -s, --status     Check if daemon is running\n"
        << "  -q, --quit       Stop running daemon\n"
        << "  -h, --help       Display this help message\n\n"
        << "      --test [FILE]\n"
        << "                   Score search results against labelled queries (default eval/queries.tsv) and\n"
        << "                   print accuracy per query type, with the default sources and then with all sources.\n";
}

// Default labelled queries for --test: eval/queries.tsv in the working directory, else next to the build dir
static std::filesystem::path default_queries_path()
{
    const std::filesystem::path relative = std::filesystem::path("eval") / "queries.tsv";
    if (std::filesystem::exists(relative)) return relative;
    const std::filesystem::path beside_binary =
        std::filesystem::path(QCoreApplication::applicationDirPath().toStdString()) / ".." / relative;
    if (std::filesystem::exists(beside_binary)) return beside_binary.lexically_normal();
    return relative;
}

// --test [FILE]: runs offline, without the UI or the daemon socket
static int run_test_mode(int argc, char* argv[])
{
    std::optional<std::filesystem::path> queries_path;
    for (int i = 2; i < argc; ++i)
    {
        const std::string_view arg = argv[i];
        if (!arg.starts_with('-') && !queries_path) queries_path = arg;
        else
        {
            std::cerr << "Unknown argument for --test: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    try
    {
        QCoreApplication app(argc, argv);
        QCoreApplication::setApplicationName("hunch");
        return run_evaluation(queries_path.value_or(default_queries_path()));
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}

int main(int argc, char* argv[])
{
    if (argc > 1 && std::string_view(argv[1]) == "--test") return run_test_mode(argc, argv);

    std::optional<ipc::Command> command;

    for (int i = 1; i < argc; ++i)
    {
        auto parsed = ipc::parse_command(argv[i]);
        if (parsed == ipc::Command::UNKNOWN)
        {
            std::cerr << "Unknown argument: " << argv[i] << "\n";
            print_usage(argv[0]);
            return 1;
        }
        command = parsed;
    }

    if (command == ipc::Command::HELP)
    {
        print_usage(argv[0]);
        return 0;
    }

    // Client mode (toggle, show, hide, quit, status)
    if (command.has_value() && *command != ipc::Command::DAEMON)
    {
        QString response;
        if (ipc::send_command(*command, &response))
        {
            std::cout << response.toStdString() << "\n";
            return 0;
        }
        std::cerr << "hunch: daemon is not running.\n"
                  << "Hint: Start it with '" << argv[0] << " --daemon'\n";
        return 1;
    }

    // If launched without args and daemon is already running, toggle it
    if (!command.has_value())
    {
        QString response;
        if (ipc::send_command(ipc::Command::TOGGLE, &response, 1000))
        {
            std::cout << response.toStdString() << "\n";
            return 0;
        }
    }

    // Daemon / Foreground mode
    try
    {
        // Launched apps get the environment from before the overrides below, so e.g. an X11-only Qt app
        // isn't forced onto the Wayland platform plugin
        const QProcessEnvironment launch_env = QProcessEnvironment::systemEnvironment();

        qputenv("QT_QPA_PLATFORM", "wayland");
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", "layer-shell");

        // Software rendering: a small launcher draws fine on the CPU, and the GL drivers it avoids loading would
        // otherwise stay resident in the daemon (~85 MB RSS, ~19 MB private after the first show). Showing is also
        // faster without a GL context to create. QT_QUICK_BACKEND still overrides it.
        if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        {
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        }

        QGuiApplication app(argc, argv);
        QGuiApplication::setApplicationName("hunch");
        QGuiApplication::setQuitOnLastWindowClosed(false);

        // Claim the socket before the slow part of startup, so a command sent meanwhile reaches this instance
        // (and is answered once the event loop runs) instead of finding no daemon or starting a second one
        ipc::Server server;
        if (!server.listen()) return 1;

        Launcher launcher(launch_env);
        // Loads the embedding model, then indexes on a worker thread while the event loop runs
        SearchEngine search_engine(launcher);
        std::cout << "[daemon] Indexing applications in the background..." << std::endl;
        QObject::connect(&search_engine,
                         &SearchEngine::busyChanged,
                         &app,
                         [&search_engine]()
                         {
                             if (search_engine.busy()) return;
                             std::cout << "[daemon] Indexing complete: " << search_engine.file_count() << " items."
                                       << std::endl;
                         });

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("searchEngine", &search_engine);
        engine.loadFromModule("Hunch", "Main");

        if (engine.rootObjects().isEmpty()) return -1;

        auto* window = qobject_cast<QWindow*>(engine.rootObjects().constFirst());
        if (!window) return -1;

        window->setVisible(false);

        auto* layer_shell = LayerShellQt::Window::get(window);
        layer_shell->setLayer(LayerShellQt::Window::LayerOverlay);
        layer_shell->setAnchors(LayerShellQt::Window::AnchorTop);
        layer_shell->setMargins(QMargins(0, 100, 0, 0));
        layer_shell->setExclusiveEdge(LayerShellQt::Window::AnchorTop);
        layer_shell->setDesiredSize(window->size());
        layer_shell->setExclusiveZone(0);
        layer_shell->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        layer_shell->setScope(QStringLiteral("hunch"));
        layer_shell->setWantsToBeOnActiveScreen(true);
        layer_shell->setActivateOnShow(true);

        QObject::connect(window,
                         &QWindow::widthChanged,
                         window,
                         [window, layer_shell]() { layer_shell->setDesiredSize(window->size()); });
        QObject::connect(window,
                         &QWindow::heightChanged,
                         window,
                         [window, layer_shell]() { layer_shell->setDesiredSize(window->size()); });

        // The surface stays a fixed size and only the panel inside animates; mask input to the panel
        // so clicks on the transparent remainder reach whatever is underneath. The zero-interval
        // timer coalesces the per-frame region updates of an animation into one per event loop pass.
        QQmlProperty input_region(window, "inputRegion");
        auto* mask_timer = new QTimer(window);
        mask_timer->setSingleShot(true);
        mask_timer->setInterval(0);
        QObject::connect(mask_timer,
                         &QTimer::timeout,
                         window,
                         [window, input_region]()
                         { window->setMask(QRegion(input_region.read().toRectF().toAlignedRect())); });
        input_region.connectNotifySignal(mask_timer, SLOT(start()));
        // The Wayland surface only exists while mapped, so reapply the mask on every show
        QObject::connect(window, &QWindow::visibleChanged, mask_timer, qOverload<>(&QTimer::start));
        mask_timer->start();

        // Once the window gains focus after being mapped in Exclusive mode,
        // drop interactivity to OnDemand so users can click away to other apps.
        QObject::connect(window,
                         &QWindow::activeChanged,
                         window,
                         [window, layer_shell]()
                         {
                             if (window->isActive())
                             {
                                 QTimer::singleShot(0,
                                                    window,
                                                    [window, layer_shell]()
                                                    {
                                                        if (window->isVisible() && window->isActive())
                                                        {
                                                            layer_shell->setKeyboardInteractivity(
                                                                LayerShellQt::Window::KeyboardInteractivityOnDemand);
                                                        }
                                                    });
                             }
                         });

        auto show_launcher = [window, layer_shell]()
        {
            layer_shell->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
            layer_shell->setWantsToBeOnActiveScreen(true);
            window->show();
            window->raise();
            window->requestActivate();
            if (window->isActive())
            {
                QTimer::singleShot(50,
                                   window,
                                   [window, layer_shell]()
                                   {
                                       if (window->isVisible() && window->isActive())
                                       {
                                           layer_shell->setKeyboardInteractivity(
                                               LayerShellQt::Window::KeyboardInteractivityOnDemand);
                                       }
                                   });
            }
        };

        auto hide_launcher = [window, layer_shell]()
        {
            window->hide();
            layer_shell->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        };

        auto toggle_launcher = [&]()
        {
            if (window->isVisible()) hide_launcher();
            else show_launcher();
        };

        server.set_handler(
            [&](ipc::Command cmd, QLocalSocket* client)
            {
                switch (cmd)
                {
                case ipc::Command::TOGGLE:
                    toggle_launcher();
                    client->write("ok: toggle\n");
                    break;
                case ipc::Command::SHOW:
                    show_launcher();
                    client->write("ok: show\n");
                    break;
                case ipc::Command::HIDE:
                    hide_launcher();
                    client->write("ok: hide\n");
                    break;
                case ipc::Command::STATUS:
                    client->write(window->isVisible() ? "running (visible" : "running (hidden");
                    client->write(search_engine.busy() ? ", indexing)\n" : ")\n");
                    break;
                case ipc::Command::PING: client->write("pong\n"); break;
                case ipc::Command::QUIT:
                    client->write("ok: quitting\n");
                    client->flush();
                    server.close();
                    // exit() rather than quit(): quit() asks every window to close first, and the QML onClosing
                    // handler refuses (it hides instead), which silently cancels the quit
                    app.exit(0);
                    break;
                default: client->write("error: unknown command\n"); break;
                }
            });

        setup_signals(&app, toggle_launcher);

        if (command != ipc::Command::DAEMON) show_launcher();

        return app.exec();
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}