#pragma once

#include <QColor>
#include <QDBusVariant>
#include <QObject>
#include <QString>

// The desktop's own look, for where there is no Omarchy theme to follow:
// whether it prefers light or dark, and its accent color. Both come from the
// settings portal, which GNOME, KDE and the others all answer, and both are
// followed live. A desktop without the portal has no preference.
class Appearance : public QObject {
    Q_OBJECT

public:
    // Tests name a portal of their own on the session bus.
    explicit Appearance(const QString &service = "org.freedesktop.portal.Desktop", QObject *parent = nullptr);

    bool light() const { return m_light; }
    // Not valid when the desktop has none.
    QColor accent() const { return m_accent; }

signals:
    void changed();

private slots:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
    void read(const QString &key, bool old = false);
    void take(const QString &key, QVariant value);

    QString m_service;
    bool m_light = false;
    QColor m_accent;
};
