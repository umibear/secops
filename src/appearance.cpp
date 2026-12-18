#include "appearance.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

const char *path = "/org/freedesktop/portal/desktop";
const char *interface = "org.freedesktop.portal.Settings";
const char *appearance = "org.freedesktop.appearance";
// GNOME's own settings, which the portal hands on. Omarchy's text size command
// sets this one too, so it is the one place every desktop's text size is read.
const char *gnome = "org.gnome.desktop.interface";

} // namespace

Appearance::Appearance(const QString &service, QObject *parent) : QObject(parent), m_service(service) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    bus.connect(m_service, path, interface, "SettingChanged", this,
                SLOT(settingChanged(QString, QString, QDBusVariant)));
    read(appearance, "color-scheme");
    read(appearance, "accent-color");
    read(gnome, "text-scaling-factor");
}

// Asked without waiting: a portal that is slow to start must not hold the
// window back, and the answer changes the colors when it comes.
void Appearance::read(const QString &group, const QString &key, bool old) {
    // ReadOne came with version 2 of the portal; before it there was Read,
    // which wraps its answer once more.
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, path, interface, old ? "Read" : "ReadOne");
    call << group << key;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, group, key, old](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QDBusVariant> reply = *call;
        call->deleteLater();
        if (reply.isValid())
            take(group, key, reply.value().variant());
        else if (!old && reply.error().type() == QDBusError::UnknownMethod)
            read(group, key, true);
    });
}

void Appearance::settingChanged(const QString &group, const QString &key, const QDBusVariant &value) {
    take(group, key, value.variant());
}

void Appearance::take(const QString &group, const QString &key, QVariant value) {
    while (value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();

    if (group == gnome && key == "text-scaling-factor") {
        // Anything but a sensible factor is the usual size.
        bool number = false;
        double scale = value.toDouble(&number);
        if (!number || !(scale >= .5 && scale <= 3))
            scale = 1;
        if (qFuzzyCompare(scale, m_textScale))
            return;
        m_textScale = scale;
        emit changed();
        return;
    }
    if (group != appearance)
        return;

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
