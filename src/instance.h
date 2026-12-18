#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

// One window a store. The first listens on a socket; a second start asks it
// to come forward, hands over what lets it do so, and leaves.
class Instance : public QObject {
    Q_OBJECT

public:
    // Where the window of this store listens: in the user's runtime
    // directory, named after the store so that each has its own.
    static QString socketPath(const QString &storePath);

    // Asks the window listening there to come forward. True when one
    // answered, and this start has nothing left to do. `token` is what the
    // desktop gave this start to activate a window with, if anything.
    static bool hand(const QString &socket, const QString &token, int timeoutMs = 500);

    explicit Instance(const QString &socket, QObject *parent = nullptr);
    // Starts listening, over whatever a window that died left behind. False
    // when the socket cannot be made, which only costs the second start its
    // shortcut.
    bool listen();

signals:
    // Another start asked this one to come forward.
    void asked(const QString &token);

private:
    QString m_socket;
    QLocalServer m_server;
};
