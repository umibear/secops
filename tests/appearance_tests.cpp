#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "appearance.h"
#include "theme.h"

// An accent as the portal sends it: red, green and blue from 0 to 1.
struct Rgb {
    double red = 0, green = 0, blue = 0;
};
Q_DECLARE_METATYPE(Rgb)

QDBusArgument &operator<<(QDBusArgument &argument, const Rgb &color) {
    argument.beginStructure();
    argument << color.red << color.green << color.blue;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Rgb &color) {
    argument.beginStructure();
    argument >> color.red >> color.green >> color.blue;
    argument.endStructure();
    return argument;
}

// A settings portal with the two settings SecOps reads.
class Portal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Settings")

public:
    uint scheme = 0;
    bool hasAccent = false;
    Rgb accent;
    // What GNOME's text scaling is set to, as any type a desktop might send.
    QVariant textScale;

    QVariant setting(const QString &group, const QString &key) {
        if (group == "org.freedesktop.appearance" && key == "color-scheme")
            return scheme;
        if (group == "org.freedesktop.appearance" && key == "accent-color" && hasAccent)
            return QVariant::fromValue(accent);
        if (group == "org.gnome.desktop.interface" && key == "text-scaling-factor" && textScale.isValid())
            return textScale;
        sendErrorReply("org.freedesktop.portal.Error.NotFound", "Requested setting not found");
        return {};
    }

    // As a real portal changes a setting: a read after it gives the new value.
    void setScheme(uint value) {
        scheme = value;
        emit SettingChanged("org.freedesktop.appearance", "color-scheme", QDBusVariant(value));
    }
    void setAccent(const Rgb &value) {
        hasAccent = true;
        accent = value;
        emit SettingChanged("org.freedesktop.appearance", "accent-color", QDBusVariant(QVariant::fromValue(value)));
    }

    void setTextScale(const QVariant &value) {
        textScale = value;
        emit SettingChanged("org.gnome.desktop.interface", "text-scaling-factor", QDBusVariant(value));
    }

public slots:
    QDBusVariant ReadOne(const QString &group, const QString &key) { return QDBusVariant(setting(group, key)); }

signals:
    void SettingChanged(const QString &group, const QString &key, const QDBusVariant &value);
};

// The portal as it was before ReadOne: Read wraps its answer once more.
class OldPortal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Settings")

public slots:
    QDBusVariant Read(const QString &, const QString &key) {
        if (key == "color-scheme")
            return QDBusVariant(QVariant::fromValue(QDBusVariant(uint(2))));
        sendErrorReply("org.freedesktop.portal.Error.NotFound", "Requested setting not found");
        return {};
    }
};

class AppearanceTests : public QObject {
    Q_OBJECT

    // The fake portal answers on a connection of its own, as a real one
    // answers from another process.
    QDBusConnection m_bus{"unset"};
    QString m_service;

    void serve(QObject *portal) {
        QVERIFY(m_bus.registerObject("/org/freedesktop/portal/desktop", portal,
                                     QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
    }

private slots:
    void initTestCase() {
        qDBusRegisterMetaType<Rgb>();
        // No session bus is a failure, not a skip: nothing here would be tested.
        QVERIFY2(QDBusConnection::sessionBus().isConnected(), "the tests need a session bus: bin/test starts one");
        m_bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "portal");
        m_service = "org.secops.tests.p" + QString::number(QCoreApplication::applicationPid());
        QVERIFY(m_bus.registerService(m_service));
    }

    void cleanup() { m_bus.unregisterObject("/org/freedesktop/portal/desktop"); }

    void readsWhatTheDesktopPrefers() {
        Portal portal;
        portal.scheme = 2;
        portal.hasAccent = true;
        portal.accent = {0.2, 0.4, 0.6};
        serve(&portal);

        Appearance desktop(m_service);
        QVERIFY(!desktop.light());
        QVERIFY(!desktop.accent().isValid());
        QTRY_VERIFY(desktop.light());
        QTRY_COMPARE(desktop.accent(), QColor::fromRgbF(0.2f, 0.4f, 0.6f));
    }

    void followsAChangeLive() {
        Portal portal;
        portal.scheme = 1;
        serve(&portal);
        Appearance desktop(m_service);
        QSignalSpy changed(&desktop, &Appearance::changed);
        QTest::qWait(200);
        // Dark is what it starts as, and no accent is no change either.
        QCOMPARE(changed.size(), 0);
        QVERIFY(!desktop.light());

        portal.setScheme(2);
        QTRY_VERIFY(desktop.light());
        portal.setAccent({1, 0, 0});
        QTRY_COMPARE(desktop.accent(), QColor("red"));
        QCOMPARE(changed.size(), 2);

        // Another group's setting of the same name is not this one.
        emit portal.SettingChanged("org.gnome.desktop.interface", "color-scheme", QDBusVariant(uint(1)));
        // An accent out of range is the desktop saying it has none.
        portal.setAccent({2, 2, 2});
        QTRY_VERIFY(!desktop.accent().isValid());
        QVERIFY(desktop.light());
    }

    void asksAnOlderPortalTheOlderWay() {
        OldPortal portal;
        serve(&portal);
        Appearance desktop(m_service);
        QTRY_VERIFY(desktop.light());
        QVERIFY(!desktop.accent().isValid());
    }

    void aDesktopWithoutThePortalHasNoPreference() {
        Appearance desktop("org.secops.tests.nobody");
        QTest::qWait(200);
        QVERIFY(!desktop.light());
        QVERIFY(!desktop.accent().isValid());
    }

    void theThemeLooksLikeTheDesktopWithoutOmarchy() {
        Portal portal;
        portal.scheme = 1;
        serve(&portal);
        Appearance desktop(m_service);
        QTemporaryDir dir;
        Theme theme(dir.path());
        theme.follow(&desktop);
        QSignalSpy changed(&theme, &Theme::changed);

        // Dark and no accent: the built-in dark palette.
        QVERIFY(!theme.light());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.background(), QColor("#0e0e10"));

        portal.setScheme(2);
        QTRY_VERIFY(theme.light());
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#cf222e"));
        // The built-in accent for light reads as text on its background.
        QCOMPARE(theme.accent(), QColor("#9a6700"));
        QCOMPARE(theme.accentForeground(), QColor("white"));

        portal.setAccent({0, 0, 1});
        QTRY_COMPARE(theme.accent(), QColor("blue"));
        QCOMPARE(theme.colors().value("accent").value<QColor>(), QColor("blue"));
        QCOMPARE(changed.size(), 2);

        // An accent too pale to read as text on paper keeps its hue and is
        // darkened until it reads.
        portal.setAccent({1, 1, 0});
        QTRY_VERIFY(theme.accent() != QColor("blue"));
        QCOMPARE(theme.accent().hslHue(), QColor("yellow").hslHue());
        QVERIFY(theme.accent().lightnessF() < QColor("yellow").lightnessF());
        QVERIFY(theme.accent().lightnessF() > .15f);
        // And one too dark for a dark window is lightened.
        portal.setScheme(1);
        portal.setAccent({0, 0, .3});
        QTRY_COMPARE(theme.accent().hslHue(), QColor("blue").hslHue());
        QVERIFY(!theme.light());
        QVERIFY(theme.accent().lightnessF() > QColor::fromRgbF(0, 0, .3f).lightnessF());
    }

    void followsTheDesktopsTextSize() {
        Portal portal;
        portal.textScale = 1.25;
        serve(&portal);
        Appearance desktop(m_service);
        QCOMPARE(desktop.textScale(), 1.0);
        QTRY_COMPARE(desktop.textScale(), 1.25);

        // The theme hands it on, Omarchy theme or not, and says when it changes.
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();
        Theme theme(dir.path());
        QCOMPARE(theme.textScale(), 1.0);
        theme.follow(&desktop);
        QCOMPARE(theme.textScale(), 1.25);
        QSignalSpy changed(&theme, &Theme::changed);
        portal.setTextScale(1.5);
        QTRY_COMPARE(theme.textScale(), 1.5);
        QCOMPARE(changed.size(), 1);

        // A factor no desktop would mean, or no number at all, is the usual size.
        portal.setTextScale(40.0);
        QTRY_COMPARE(desktop.textScale(), 1.0);
        portal.setTextScale(2.0);
        QTRY_COMPARE(desktop.textScale(), 2.0);
        portal.setTextScale(QString("large"));
        QTRY_COMPARE(desktop.textScale(), 1.0);
        portal.setTextScale(0.0);
        QTest::qWait(100);
        QCOMPARE(desktop.textScale(), 1.0);
    }

    void anOmarchyThemeWinsOverTheDesktop() {
        Portal portal;
        portal.scheme = 2;
        portal.hasAccent = true;
        portal.accent = {0, 0, 1};
        serve(&portal);
        Appearance desktop(m_service);
        QTRY_VERIFY(desktop.light());
        QTRY_VERIFY(desktop.accent().isValid());

        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("mode = \"dark\"\naccent = \"#112233\"\nbackground = \"#000000\"\n");
        colors.close();

        Theme theme(dir.path());
        theme.follow(&desktop);
        QSignalSpy changed(&theme, &Theme::changed);
        QVERIFY(!theme.light());
        QCOMPARE(theme.accent(), QColor("#112233"));
        portal.setScheme(1);
        QTest::qWait(200);
        QCOMPARE(changed.size(), 0);
    }
};

QTEST_MAIN(AppearanceTests)
#include "appearance_tests.moc"
