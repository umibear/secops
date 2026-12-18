#include "notices.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace {

const char *path = "/org/freedesktop/Notifications";
const char *interface = "org.freedesktop.Notifications";

} // namespace

DesktopNotices::DesktopNotices(const QString &service, QObject *parent) : QObject(parent), m_service(service) {}

void DesktopNotices::show(const Notice &notice) {
    if (!QDBusConnection::sessionBus().isConnected())
        return;
    // A service that reads the body as markup would read a headline's "<b>"
    // as markup too, so what it can do is asked before the first notice.
    if (!m_asked) {
        m_asked = true;
        m_asking = true;
        const QDBusMessage ask = QDBusMessage::createMethodCall(m_service, path, interface, "GetCapabilities");
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask, 5000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
            call->deleteLater();
            const QDBusPendingReply<QStringList> reply = *call;
            m_asking = false;
            // No answer is no service: there is nobody to show the notices.
            const bool there = !reply.isError();
            m_markup = there && reply.value().contains("body-markup");
            // One may start later, so the next notice asks again.
            m_asked = there;
            const QList<Notice> waiting = m_waiting;
            m_waiting.clear();
            for (const Notice &notice : waiting) {
                if (there)
                    send(notice);
            }
            settle();
        });
    }
    if (m_asking)
        m_waiting << notice;
    else
        send(notice);
}

void DesktopNotices::send(const Notice &notice) {
    QStringList lines;
    for (const QString &line : notice.lines)
        lines << (m_markup ? line.toHtmlEscaped() : line);
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, path, interface, "Notify");
    message << QString("SecOps")                      // the app's name
            << uint(0)                                // replaces no earlier notice
            << QString("secops")                      // its icon
            << notice.title                           // always plain text
            << lines.join('\n')
            << QStringList()                          // no actions
            << QVariantMap{{"desktop-entry", QString("secops")}}
            << -1;                                    // shown as long as the desktop shows any
    ++m_pending;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        --m_pending;
        settle();
    });
}

void DesktopNotices::settle() {
    if (!busy())
        emit idle();
}
