// secops — a security briefing: news, advisories, exploited CVEs, threat intel and CTFs.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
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
#include "launcher.h"
#include "store.h"
#include "theme.h"
#include "translator.h"
#include "transport.h"

int main(int argc, char *argv[]) {
    // QGuiApplication gives up without a display before it has seen the
    // arguments, and these need no window.
    for (int i = 1; i < argc; ++i)
        for (const char *option : {"--help", "-h", "--help-all", "--version", "-v", "--install", "--uninstall"})
            if (qstrcmp(argv[i], option) == 0)
                qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("secops");
    app.setApplicationVersion("0.1.0");

    QCommandLineParser arguments;
    arguments.setApplicationDescription("A security briefing: news, advisories, exploited CVEs, threat intel and CTFs.");
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption offline("offline", "Show what is stored and fetch nothing.");
    arguments.addOption(offline);
    const QCommandLineOption install("install", "Add SecOps to the app launcher, running this file.");
    const QCommandLineOption uninstall("uninstall", "Take SecOps out of the app launcher again.");
    arguments.addOption(install);
    arguments.addOption(uninstall);
    arguments.process(app);

    if (arguments.isSet(install) || arguments.isSet(uninstall)) {
        const QString directory = Launcher::dataDirectory();
        const QString problem = arguments.isSet(install) ? Launcher::install(directory, Launcher::program())
                                                         : Launcher::uninstall(directory);
        QTextStream out(problem.isEmpty() ? stdout : stderr);
        if (!problem.isEmpty())
            out << problem << '\n';
        else if (arguments.isSet(install))
            out << "SecOps is in the app launcher and runs " << Launcher::program() << '\n';
        else
            out << "SecOps is out of the app launcher\n";
        return problem.isEmpty() ? 0 : 1;
    }

    // Matches the window to secops.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("secops");
    app.setWindowIcon(QIcon::fromTheme("secops", QIcon(":/secops.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes. Where no Omarchy
    // language is picked, the system's is the user's.
    Translator translator({}, ":/i18n", nullptr, true);
    app.installTranslator(&translator);

    // Omarchy's theme where there is one, the desktop's own look elsewhere.
    Appearance desktop;
    Theme theme;
    theme.follow(&desktop);
    Store store(Store::defaultPath());
    NetworkTransport network;
    Backend backend(&store, &network);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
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
