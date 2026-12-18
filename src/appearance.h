#pragma once

#include <QColor>
#include <QDBusVariant>
#include <QObject>
#include <QString>

// What the desktop says about how things should look: whether it prefers
// light or dark, its accent color, and how large its text is set. All come
// from the settings portal and are followed live. Light or dark and the
// accent are for where there is no Omarchy theme to follow; the text size is
// for every desktop, since Omarchy sets it through the same setting GNOME
// uses. A desktop without the portal has no preference.
class Appearance : public QObject {
    Q_OBJECT

public:
    // Tests name a portal of their own on the session bus.
    explicit Appearance(const QString &service = "org.freedesktop.portal.Desktop", QObject *parent = nullptr);

    bool light() const { return m_light; }
    // Not valid when the desktop has none.
    QColor accent() const { return m_accent; }
    // 1 is the usual size, 1.25 a quarter larger.
    double textScale() const { return m_textScale; }

signals:
    void changed();

private slots:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
    void read(const QString &group, const QString &key, bool old = false);
    void take(const QString &group, const QString &key, QVariant value);

    QString m_service;
    bool m_light = false;
    QColor m_accent;
    double m_textScale = 1;
};
