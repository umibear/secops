#pragma once

#include <QDBusPendingCallWatcher>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

// Something worth interrupting the user for: a line and a few more under it.
// Both are plain text, whatever they hold.
struct Notice {
    QString title;
    QStringList lines;
};

// Where a notice goes. Tests collect them.
class Notices {
public:
    virtual ~Notices() = default;
    virtual void show(const Notice &notice) = 0;
};

// The desktop's notifications, over D-Bus. A desktop with no notification
// service shows none, and that is all that happens.
class DesktopNotices : public QObject, public Notices {
    Q_OBJECT

public:
    // Tests name a service of their own on the session bus.
    explicit DesktopNotices(const QString &service = "org.freedesktop.Notifications", QObject *parent = nullptr);

    void show(const Notice &notice) override;
    // Whether a notice is still on its way to the desktop.
    bool busy() const { return m_asking || m_pending > 0; }

signals:
    // Every notice handed in has been delivered, or could not be.
    void idle();

private:
    void send(const Notice &notice);
    void settle();

    QString m_service;
    bool m_asked = false;  // what the service can show has been asked for
    bool m_asking = false; // and not answered yet
    bool m_markup = false; // the service reads a body as markup
    QList<Notice> m_waiting;
    int m_pending = 0;
};
