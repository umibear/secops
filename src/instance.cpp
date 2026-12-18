#include "instance.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QLocalSocket>
#include <QStandardPaths>

namespace {

// A token is the desktop's and opaque, and it arrives over a socket: only
// what could be one is kept.
QString cleaned(const QByteArray &line) {
    QString token;
    for (const char c : line.left(256)) {
        if (c > 0x20 && c < 0x7f)
            token += QLatin1Char(c);
    }
    return token;
}

} // namespace

QString Instance::socketPath(const QString &storePath) {
    const QString store = QFileInfo(storePath).absoluteFilePath();
    const QString name =
        "secops-" + QString::fromLatin1(QCryptographicHash::hash(store.toUtf8(), QCryptographicHash::Sha1).toHex().left(12)) + ".sock";
    // A socket's path is short by law, and the runtime directory's is; the
    // store's own directory is the fallback where there is none.
    QString directory = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (directory.isEmpty())
        directory = QFileInfo(store).absolutePath();
    return directory + '/' + name;
}

bool Instance::hand(const QString &socket, const QString &token, int timeoutMs) {
    QLocalSocket asking;
    asking.connectToServer(socket);
    if (!asking.waitForConnected(timeoutMs))
        return false;
    asking.write(token.toUtf8() + '\n');
    // A window that hangs has not taken it: only an answer counts.
    while (!asking.canReadLine()) {
        if (!asking.waitForReadyRead(timeoutMs))
            return false;
    }
    return asking.readLine().trimmed() == "ok";
}

Instance::Instance(const QString &socket, QObject *parent) : QObject(parent), m_socket(socket) {
    // The runtime directory is the user's alone, and so is this.
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *asking = m_server.nextPendingConnection()) {
            connect(asking, &QLocalSocket::disconnected, asking, &QObject::deleteLater);
            connect(asking, &QLocalSocket::readyRead, this, [this, asking] {
                if (!asking->canReadLine())
                    return;
                const QString token = cleaned(asking->readLine().trimmed());
                asking->write("ok\n");
                asking->flush();
                asking->disconnectFromServer();
                emit asked(token);
            });
        }
    });
}

bool Instance::listen() {
    // Nobody answered there, or this would not be listening: what is left of
    // a window that died goes.
    QLocalServer::removeServer(m_socket);
    return m_server.listen(m_socket);
}
