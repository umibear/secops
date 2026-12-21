#include <QTemporaryDir>
#include <QtTest>

#include "launcher.h"

class LauncherTests : public QObject {
    Q_OBJECT

    static QByteArray read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private slots:
    void writesAnEntryThatRunsTheFile() {
        QTemporaryDir dir;
        const QString program = "/opt/apps/SecOps-0.1.0-x86_64.AppImage";
        QCOMPARE(Launcher::install(dir.path(), program), QString());

        const QStringList entry = QString::fromUtf8(read(dir.path() + "/applications/secops.desktop")).split('\n');
        QCOMPARE(entry.first(), QString("[Desktop Entry]"));
        QVERIFY(entry.contains("Name=SecOps"));
        QVERIFY(entry.contains("Icon=secops"));
        QVERIFY(entry.contains("Exec=" + program));
        // A launcher hides the entry once the file has gone.
        QVERIFY(entry.contains("TryExec=" + program));
        QCOMPARE(entry.filter(QRegularExpression("^Exec=")).size(), 1);

        // The icon is the app's own.
        const QByteArray icon = read(dir.path() + "/icons/hicolor/scalable/apps/secops.svg");
        QVERIFY(!icon.isEmpty());
        QCOMPARE(icon, read(":/secops.svg"));

        // Again, as after downloading a newer version elsewhere.
        QCOMPARE(Launcher::install(dir.path(), "/opt/apps/SecOps-0.2.0-x86_64.AppImage"), QString());
        QVERIFY(read(dir.path() + "/applications/secops.desktop").contains("Exec=/opt/apps/SecOps-0.2.0-x86_64.AppImage\n"));
    }

    void quotesAPathALauncherWouldSplit() {
        QCOMPARE(Launcher::quoted("/usr/bin/secops"), QString("/usr/bin/secops"));
        QCOMPARE(Launcher::quoted("/home/a b/SecOps.AppImage"), QString("\"/home/a b/SecOps.AppImage\""));
        QCOMPARE(Launcher::quoted("/a/$HOME/`x`/\"q\""), QString("\"/a/\\$HOME/\\`x\\`/\\\"q\\\"\""));
        QCOMPARE(Launcher::quoted("/a/100%/secops"), QString("/a/100%%/secops"));
        QCOMPARE(Launcher::quoted("/a/it's/secops"), QString("\"/a/it's/secops\""));

        QTemporaryDir dir;
        QCOMPARE(Launcher::install(dir.path(), "/home/a b/Sec\\Ops.AppImage"), QString());
        const QByteArray entry = read(dir.path() + "/applications/secops.desktop");
        // Quoted for the launcher, and its backslashes doubled once more for the file.
        QVERIFY(entry.contains("Exec=\"/home/a b/Sec\\\\\\\\Ops.AppImage\"\n"));
        QVERIFY(entry.contains("TryExec=/home/a b/Sec\\\\Ops.AppImage\n"));
    }

    void refusesWhatCannotBeAnEntry() {
        QTemporaryDir dir;
        QVERIFY(!Launcher::install(dir.path(), "/tmp/a\nExec=evil").isEmpty());
        QVERIFY(!Launcher::install(dir.path(), "secops").isEmpty());
        QVERIFY(!Launcher::install({}, "/usr/bin/secops").isEmpty());
        QVERIFY(!QFileInfo::exists(dir.path() + "/applications/secops.desktop"));

        // Somewhere that cannot be written is said, not passed over.
        QFile blocker(dir.path() + "/applications");
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(!Launcher::install(dir.path(), "/usr/bin/secops").isEmpty());
    }

    void takesItOutAgain() {
        QTemporaryDir dir;
        // Nothing there is nothing wrong.
        QCOMPARE(Launcher::uninstall(dir.path()), QString());

        QCOMPARE(Launcher::install(dir.path(), "/usr/bin/secops"), QString());
        QVERIFY(QDir(dir.path()).mkpath("applications") && QFile::copy(":/secops.svg", dir.path() + "/applications/other.desktop"));
        QCOMPARE(Launcher::uninstall(dir.path()), QString());
        QVERIFY(!QFileInfo::exists(dir.path() + "/applications/secops.desktop"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/icons/hicolor/scalable/apps/secops.svg"));
        // Only its own two files.
        QVERIFY(QFileInfo::exists(dir.path() + "/applications/other.desktop"));
    }

    void writesTheUnitsOfTheBackgroundFetch() {
        QTemporaryDir dir;
        QCOMPARE(Launcher::install(dir.path(), "/home/a b/Sec$Ops 100%.AppImage"), QString());
        const QByteArray service = read(dir.path() + "/systemd/user/secops-fetch.service");
        // Quoted for systemd, with its own two characters written twice.
        QVERIFY2(service.contains("\nExecStart=\"/home/a b/Sec$$Ops 100%%.AppImage\" --fetch\n"), service.constData());
        QVERIFY(service.contains("Type=oneshot"));
        const QByteArray timer = read(dir.path() + "/systemd/user/secops-fetch.timer");
        QVERIFY(timer.contains("OnUnitActiveSec=30min"));
        QVERIFY(timer.contains("WantedBy=timers.target"));
        QCOMPARE(Launcher::unitQuoted("/a/\"q\"/b\\c"), QString("\"/a/\\\"q\\\"/b\\\\c\""));

        QCOMPARE(Launcher::uninstall(dir.path()), QString());
        QVERIFY(!QFileInfo::exists(dir.path() + "/systemd/user/secops-fetch.service"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/systemd/user/secops-fetch.timer"));
    }

    void runsTheAppImageItCameFrom() {
        QTemporaryDir dir;
        const QString image = dir.path() + "/SecOps.AppImage";
        QFile file(image);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        qputenv("APPIMAGE", image.toUtf8());
        QCOMPARE(Launcher::program(), image);
        // A name left behind by something else is not believed.
        qputenv("APPIMAGE", "/nowhere/SecOps.AppImage");
        QCOMPARE(Launcher::program(), QCoreApplication::applicationFilePath());
        qunsetenv("APPIMAGE");
        QCOMPARE(Launcher::program(), QCoreApplication::applicationFilePath());
    }

    void keepsACopyOfTheAppImage() {
        QTemporaryDir dir;
        const QString data = dir.path() + "/data";
        const QString download = dir.path() + "/SecOps-0.1.0-x86_64.AppImage";
        const QByteArray bytes = QByteArray(3 << 20, 'a') + "end";
        QFile file(download);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
        file.close();

        const QString kept = Launcher::keptImage(data);
        QCOMPARE(kept, data + "/secops/SecOps.AppImage");
        QCOMPARE(Launcher::keep(data, download), QString());
        QCOMPARE(read(kept), bytes);
        QVERIFY(QFileInfo(kept).isExecutable());
        // The download can go once it is kept.
        QVERIFY(QFile::remove(download));
        QVERIFY(QFileInfo::exists(kept));

        // A newer one replaces it whole.
        const QString newer = dir.path() + "/SecOps-0.2.0-x86_64.AppImage";
        QFile next(newer);
        QVERIFY(next.open(QIODevice::WriteOnly) && next.write("newer") == 5);
        next.close();
        QCOMPARE(Launcher::keep(data, newer), QString());
        QCOMPARE(read(kept), QByteArray("newer"));
        QCOMPARE(QDir(data + "/secops").entryList(QDir::Files), QStringList({"SecOps.AppImage"}));

        // The copy, run from the launcher and installed again, is left as it is.
        QCOMPARE(Launcher::keep(data, kept), QString());
        QCOMPARE(read(kept), QByteArray("newer"));

        // What cannot be read or written is said.
        QVERIFY(!Launcher::keep(data, dir.path() + "/nowhere.AppImage").isEmpty());
        QVERIFY(!Launcher::keep({}, newer).isEmpty());
        QFile blocker(dir.path() + "/blocked");
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(!Launcher::keep(dir.path() + "/blocked", newer).isEmpty());

        // Taken out with the rest, and the store beside it left alone.
        QFile store(data + "/secops/secops.db");
        QVERIFY(store.open(QIODevice::WriteOnly));
        store.close();
        QCOMPARE(Launcher::install(data, kept), QString());
        QCOMPARE(Launcher::uninstall(data), QString());
        QVERIFY(!QFileInfo::exists(kept));
        QVERIFY(QFileInfo::exists(data + "/secops/secops.db"));
    }

    void knowsWhenTheLauncherRunsThisAppImage() {
        QTemporaryDir dir;
        const QString data = dir.path() + "/data";
        const QString image = dir.path() + "/Sec\\Ops 0.1.0.AppImage";
        QFile file(image);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();

        // Nothing installed, nothing run.
        QCOMPARE(Launcher::installed(data), QString());
        qputenv("APPIMAGE", image.toUtf8());
        QVERIFY(!Launcher::runsThisImage(data));

        // The entry gives back the path as it was, whatever was escaped in it.
        QCOMPARE(Launcher::install(data, image), QString());
        QCOMPARE(Launcher::installed(data), image);
        QVERIFY(Launcher::runsThisImage(data));

        // A newer one installed, and this one is no longer the launcher's.
        QCOMPARE(Launcher::install(data, dir.path() + "/SecOps-0.2.0.AppImage"), QString());
        QVERIFY(!Launcher::runsThisImage(data));

        // A build or a package is never an AppImage, whatever the entry says.
        QCOMPARE(Launcher::install(data, QCoreApplication::applicationFilePath()), QString());
        qunsetenv("APPIMAGE");
        QVERIFY(!Launcher::runsThisImage(data));
        qputenv("APPIMAGE", "/nowhere/SecOps.AppImage");
        QVERIFY(!Launcher::runsThisImage(data));
        qunsetenv("APPIMAGE");

        QCOMPARE(Launcher::uninstall(data), QString());
        QCOMPARE(Launcher::installed(data), QString());
    }
};

QTEST_MAIN(LauncherTests)
#include "launcher_tests.moc"
