#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <functional>
#include <string_view>

namespace ipc
{

enum class Command
{
    TOGGLE,
    SHOW,
    HIDE,
    QUIT,
    PING,
    STATUS,
    DAEMON,
    HELP,
    UNKNOWN,
};

Command parse_command(std::string_view str);
Command parse_command(const char* str);
QString command_to_string(Command cmd);
QString socket_path();

bool send_command(Command command, QString* response = nullptr, int timeout_ms = 2000);

class Server : public QObject
{
    Q_OBJECT

public:
    using Handler = std::function<void(Command, QLocalSocket*)>;

    explicit Server(QObject* parent = nullptr);
    ~Server() override;

    // Claims the socket, failing if another instance is running. Call it before slow startup work so other
    // instances see this one straight away; commands sent meanwhile wait until the event loop runs.
    bool listen();
    void close();

    // Called for every command received; set it before the event loop starts
    void set_handler(Handler handler) { m_handler = std::move(handler); }

private slots:
    void onNewConnection();

private:
    QLocalServer m_server;
    QString m_path;
    Handler m_handler;
};

} // namespace ipc
