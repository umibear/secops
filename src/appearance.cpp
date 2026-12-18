#include "appearance.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

const char *path = "/org/freedesktop/portal/desktop";
const char *interface = "org.freedesktop.portal.Settings";
const char *group = "org.freedesktop.appearance";

} // namespace

Appearance::Appearance(const QString &service, QObject *parent) : QObject(parent), m_service(service) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    bus.connect(m_service, path, interface, "SettingChanged", this,
                SLOT(settingChanged(QString, QString, QDBusVariant)));
    read("color-scheme");
    read("accent-color");
}

// Asked without waiting: a portal that is slow to start must not hold the
// window back, and the answer changes the colors when it comes.
void Appearance::read(const QString &key, bool old) {
    // ReadOne came with version 2 of the portal; before it there was Read,
    // which wraps its answer once more.
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, path, interface, old ? "Read" : "ReadOne");
    call << QString(group) << key;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, key, old](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QDBusVariant> reply = *call;
        call->deleteLater();
        if (reply.isValid())
            take(key, reply.value().variant());
        else if (!old && reply.error().type() == QDBusError::UnknownMethod)
            read(key, true);
    });
}

void Appearance::settingChanged(const QString &changedGroup, const QString &key, const QDBusVariant &value) {
    if (changedGroup == group)
        take(key, value.variant());
}

void Appearance::take(const QString &key, QVariant value) {
    while (value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();

    if (key == "color-scheme") {
        // 0 is no preference, 1 prefers dark, 2 prefers light.
        const bool light = value.toUInt() == 2;
        if (light == m_light)
            return;
        m_light = light;
        emit changed();
    } else if (key == "accent-color") {
        // Red, green and blue from 0 to 1; anything outside that says none.
        QColor accent;
        if (value.userType() == qMetaTypeId<QDBusArgument>()) {
            const QDBusArgument argument = value.value<QDBusArgument>();
            if (argument.currentType() == QDBusArgument::StructureType) {
                double red = -1, green = -1, blue = -1;
                argument.beginStructure();
                argument >> red >> green >> blue;
                argument.endStructure();
                if (red >= 0 && red <= 1 && green >= 0 && green <= 1 && blue >= 0 && blue <= 1)
                    accent = QColor::fromRgbF(float(red), float(green), float(blue));
            }
        }
        if (accent == m_accent)
            return;
        m_accent = accent;
        emit changed();
    }
}
