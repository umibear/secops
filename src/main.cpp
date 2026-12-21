// secops — a security briefing: news, advisories, exploited CVEs, threat intel and CTFs.

#include <QCommandLineParser>
#include <QEventLoop>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <algorithm>

#include "appearance.h"
#include "backend.h"
#include "background.h"
#include "instance.h"
#include "launcher.h"
#include "store.h"
#include "theme.h"
#include "translator.h"
#include "transport.h"
#include "windowstate.h"

int main(int argc, char *argv[]) {
    // QGuiApplication gives up without a display before it has seen the
    // arguments, and these need no window.
    for (int i = 1; i < argc; ++i)
        for (const char *option :
             {"--help", "-h", "--help-all", "--version", "-v", "--install", "--uninstall", "--fetch", "--status"})
            if (qstrcmp(argv[i], option) == 0)
                qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("secops");
    app.setApplicationVersion("0.1.4");

    QCommandLineParser arguments;
    arguments.setApplicationDescription("A security briefing: news, advisories, exploited CVEs, threat intel and CTFs.");
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption offline("offline", "Show what is stored and fetch nothing.");
    arguments.addOption(offline);
    const QCommandLineOption fetch("fetch", "Fetch what is due with no window, notify of what is new, and exit.");
    const QCommandLineOption status("status", "Print the threat level and the unread counts as JSON, and exit.");
    arguments.addOption(fetch);
    arguments.addOption(status);
    const QCommandLineOption install(
        "install", "Add SecOps to the app launcher, with the units of the background fetch. An AppImage is copied to "
                   "~/.local/share/secops first, and the launcher runs the copy.");
    const QCommandLineOption uninstall("uninstall", "Take SecOps out of the app launcher again.");
    arguments.addOption(install);
    arguments.addOption(uninstall);
    arguments.process(app);

    if (arguments.isSet(install) || arguments.isSet(uninstall)) {
        const QString directory = Launcher::dataDirectory();
        QString program = Launcher::program();
        QString problem;
        if (arguments.isSet(install)) {
            // An AppImage is kept where the launcher can count on it, not where
            // it was downloaded.
            if (const QString image = Launcher::image(); !image.isEmpty()) {
                problem = Launcher::keep(directory, image);
                program = Launcher::keptImage(directory);
            }
            if (problem.isEmpty())
                problem = Launcher::install(directory, program);
        } else {
            problem = Launcher::uninstall(directory);
        }
        QTextStream out(problem.isEmpty() ? stdout : stderr);
        if (!problem.isEmpty())
            out << problem << '\n';
        else if (arguments.isSet(install))
            out << "SecOps is in the app launcher and runs " << program << '\n';
        else
            out << "SecOps is out of the app launcher\n";
        return problem.isEmpty() ? 0 : 1;
    }

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes. Where no Omarchy
    // language is picked, the system's is the user's.
    Translator translator({}, ":/i18n", nullptr, true);
    app.installTranslator(&translator);

    if (arguments.isSet(fetch) || arguments.isSet(status)) {
        QTextStream out(stdout), err(stderr);
        Store store(Store::defaultPath());
        if (!store.ok()) {
            err << "The store could not be opened: " << store.error() << '\n';
            return 1;
        }
        if (arguments.isSet(status)) {
            out << Background::status(&store) << '\n';
            return 0;
        }
        // An open window fetches by itself, and tells of what is new too.
        QLockFile lock(Background::lockPath());
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0)) {
            out << "SecOps is open and fetches by itself\n";
            return 0;
        }
        NetworkTransport network;
        DesktopNotices notices;
        const QStringList problems = Background::fetch(&store, &network, &notices);
        if (notices.busy()) {
            QEventLoop delivering;
            QObject::connect(&notices, &DesktopNotices::idle, &delivering, &QEventLoop::quit);
            delivering.exec();
        }
        // A source that is down is said, and tried again next time.
        for (const QString &problem : problems)
            err << problem << '\n';
        return 0;
    }

    // One window a store: a second start brings the first forward and is
    // done. A window drawn for a screenshot is nobody's second.
    const bool looking = !qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT");
    Instance instance(Instance::socketPath(Store::defaultPath()));
    if (!looking && Instance::hand(Instance::socketPath(Store::defaultPath()), qEnvironmentVariable("XDG_ACTIVATION_TOKEN"))) {
        QTextStream(stdout) << "SecOps is already open\n";
        return 0;
    }

    // Matches the window to secops.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("secops");
    app.setWindowIcon(QIcon::fromTheme("secops", QIcon(":/secops.svg")));

    QQuickStyle::setStyle("Material");

    // Omarchy's theme where there is one, the desktop's own look elsewhere.
    Appearance desktop;
    Theme theme;
    theme.follow(&desktop);
    Store store(Store::defaultPath());
    NetworkTransport network;
    Backend backend(&store, &network);
    backend.setPinned(Launcher::runsThisImage(Launcher::dataDirectory()));
    DesktopNotices notices;
    // A window drawn for a screenshot is nobody's to be told things by.
    if (qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT"))
        backend.setNotices(&notices);

    // The one who fetches holds the lock, so a background fetch leaves an
    // open window to it. Should one be running just now, the window shows
    // what it brought when it is done, and takes over.
    QLockFile lock(Background::lockPath());
    lock.setStaleLockTime(0);
    QFileSystemWatcher fetching;
    if (!arguments.isSet(offline) && !lock.tryLock(0)) {
        const auto takeOver = [&] {
            if (!lock.tryLock(0))
                return;
            fetching.removePaths(fetching.directories());
            backend.reload();
        };
        QObject::connect(&fetching, &QFileSystemWatcher::directoryChanged, &app, takeOver);
        fetching.addPath(QFileInfo(Background::lockPath()).absolutePath());
        takeOver();
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    // The window comes back as it was left. One drawn for a screenshot is
    // sized by whoever asked for it, and leaves nothing behind.
    if (!looking)
        engine.setInitialProperties(WindowState::initial(&store));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && !looking) {
        auto *state = new WindowState(&store, window, window);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, state, &WindowState::save);
        // On Wayland a window may only come forward with a token from
        // whatever the user just did, which the second start was given and
        // Qt looks for in the environment.
        QObject::connect(&instance, &Instance::asked, window, [window](const QString &token) {
            if (!token.isEmpty())
                qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
            if (window->visibility() == QWindow::Minimized)
                window->showNormal();
            window->raise();
            window->requestActivate();
        });
        instance.listen();
    }
    if (!arguments.isSet(offline))
        backend.start();

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") != 0
                        || !shortcut->property("enabled").toBool())
                        continue;
                    // A shortcut answers to one key or to several.
                    QVariantList sequences = shortcut->property("sequences").toList();
                    sequences << shortcut->property("sequence");
                    const bool answers = std::any_of(sequences.cbegin(), sequences.cend(), [&key](const QVariant &sequence) {
                        return !sequence.toString().isEmpty() && QKeySequence(sequence.toString()) == key;
                    });
                    if (answers) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
