#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "fakes.h"
#include "theme.h"
#include "translator.h"
#include "windowstate.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// Types into whatever has the keyboard, a key at a time.
void type(QWindow *window, const QString &text) {
    for (const QChar c : text)
        QTest::keyClick(window, c.toLatin1());
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class SecOpsTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorCanFollowTheSystemInstead() {
        // No Omarchy language file: the system's locale is the language and
        // the formats, whatever this machine's is.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path(), nullptr, true);
        QCOMPARE(translator.language(), Translator::code(QLocale::system()));
        QCOMPARE(QLocale(), QLocale::system());

        // A pick made in Omarchy still wins, and is seen when it is made.
        QVERIFY(write(dir.path() + "/da.json", "{\"Save\": \"Gem\"}"));
        QVERIFY(write(dir.path() + "/language", "da\n"));
        QTRY_COMPARE(translator.language(), QString("da"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Gem"));
        QLocale::setDefault(QLocale::c());
    }

    void namesALocaleAsOmarchyDoes() {
        QCOMPARE(Translator::code(QLocale("fi_FI")), QString("fi-FI"));
        QCOMPARE(Translator::code(QLocale("pt_BR")), QString("pt-BR"));
        QCOMPARE(Translator::code(QLocale("en_US")), QString("en-US"));
        QCOMPARE(Translator::code(QLocale::c()), QString("en"));
        // Every code it gives is one a language file could hold.
        QTemporaryDir dir;
        for (const QLocale &locale : {QLocale("fi_FI"), QLocale("zh_CN"), QLocale("fil_PH"), QLocale::c()}) {
            QVERIFY(write(dir.path() + "/language", Translator::code(locale).toUtf8() + "\n"));
            QCOMPARE(Translator::readLanguage(dir.path() + "/language"), Translator::code(locale));
        }
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowComesBackAsItWasLeft() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        Theme theme(dir.path());
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        Backend backend(&store, &network, [] { return fixtureMorning(); });
        // A first run has nothing to go by, and the window keeps its own size.
        QCOMPARE(WindowState::initial(&store), QVariantMap());

        QStringList warnings;
        const auto open = [&](QQmlApplicationEngine &engine) {
            connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
                for (const auto &error : errors)
                    warnings << error.toString();
            });
            engine.rootContext()->setContextProperty("translator", &translator);
            engine.rootContext()->setContextProperty("theme", &theme);
            engine.rootContext()->setContextProperty("backend", &backend);
            engine.setInitialProperties(WindowState::initial(&store));
            engine.load(QUrl("qrc:/Main.qml"));
            auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            return window && QTest::qWaitForWindowExposed(window) ? window : nullptr;
        };
        {
            QQmlApplicationEngine engine;
            QQuickWindow *window = open(engine);
            QVERIFY(window);
            QCOMPARE(window->size(), QSize(1280, 800));
            WindowState state(&store, window);
            QSignalSpy resized(window, &QWindow::heightChanged);
            window->resize(900, 700);
            QTRY_VERIFY(resized.count() > 0);
            QCOMPARE(window->size(), QSize(900, 700));
            window->setProperty("pane", "kev");
            // Closed before the app quits, as a compositor's close button does.
            window->close();
            state.save();
        }
        QCOMPARE(store.value("window:size"), QString("900x700"));
        {
            QQmlApplicationEngine engine;
            QQuickWindow *window = open(engine);
            QVERIFY(window);
            QCOMPARE(window->size(), QSize(900, 700));
            QCOMPARE(window->property("pane").toString(), QString("kev"));
            QCOMPARE(window->visibility(), QWindow::Windowed);
            // The third column comes back with what it showed, wherever
            // the keyboard was.
            window->setProperty("pane", "ctf");
            window->setProperty("pane", "news");
            // Filling the screen is kept as that, with the size it had before.
            WindowState state(&store, window);
            window->showMaximized();
            QTRY_COMPARE(window->visibility(), QWindow::Maximized);
            state.save();
        }
        QCOMPARE(store.value("window:size"), QString("900x700"));
        QCOMPARE(WindowState::initial(&store).value("visibility").toInt(), int(QWindow::Maximized));
        QCOMPARE(store.value("window:pane"), QString("news"));
        QCOMPARE(store.value("window:side"), QString("ctf"));
        {
            QQmlApplicationEngine engine;
            QQuickWindow *window = open(engine);
            QVERIFY(window);
            QTRY_COMPARE(window->visibility(), QWindow::Maximized);
            QCOMPARE(window->property("pane").toString(), QString("news"));
            QCOMPARE(window->property("side").toString(), QString("ctf"));
        }
        // Nothing a damaged store says is taken for a size or a pane.
        store.setValue("window:size", "9x99999");
        store.setValue("window:pane", "elsewhere");
        store.setValue("window:side", "news");
        store.setValue("window:maximized", "0");
        QCOMPARE(WindowState::initial(&store), QVariantMap());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language, theme and store, a played-back network and a held
        // clock, so the test never depends on the desktop or the day.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        network.answer("api.first.org/data/v1/epss?cve=CVE-2026-151754", fixture("epss.json"));
        const qint64 now = fixtureMorning();
        Backend backend(&store, &network, [now] { return now; });
        QList<QUrl> opened;
        backend.setOpener([&](const QUrl &url) { opened << url; });
        QStringList copied;
        backend.setCopier([&](const QString &text) { copied << text; });
        // Every headline, so the first row is the newest of them all.
        for (const QString &topic : backend.topics())
            backend.toggleTopic(topic);
        backend.refresh();

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTRY_VERIFY(backend.active());

        // Wide, three columns show at once, the third with the exploited
        // CVEs, and the lists hold the backend's rows.
        auto *root = window->contentItem();
        auto *newsList = item(root, "newsList");
        auto *kevList = item(root, "kevList");
        QVERIFY(newsList && kevList);
        QCOMPARE(newsList->property("count").toInt(), backend.news()->count());
        QCOMPARE(kevList->property("count").toInt(), 7);
        for (const char *pane : {"newsPane", "vulnPane", "kevPane"})
            QVERIFY2(item(root, pane)->isVisible(), pane);
        for (const char *pane : {"intelPane", "ctfPane"})
            QVERIFY2(!item(root, pane)->isVisible(), pane);
        QCOMPARE(item(root, "botnets")->property("text").toString(), QString("C2 1 up"));
        QCOMPARE(item(root, "level")->property("text").toString(), QString("● GREEN"));
        QVERIFY(item(root, "status")->property("text").toString().contains("5 KEV added this week · 8 in the catalog"));
        QVERIFY(!item(root, "problems")->isVisible());

        // No row is marked as chosen until one is: the first key shows where
        // the keyboard is and does nothing else, and a rest hides it again.
        QCOMPARE(window->property("pane").toString(), QString("news"));
        QCOMPARE(window->property("cursor").toBool(), false);
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(window->property("cursor").toBool(), true);
        QCOMPARE(backend.news()->get(0).value("read").toBool(), false);
        window->setProperty("restAfter", 30);
        QTest::keyClick(window, Qt::Key_Home);
        QTRY_COMPARE(window->property("cursor").toBool(), false);
        window->setProperty("restAfter", 60000);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(opened.isEmpty());
        QCOMPARE(window->property("cursor").toBool(), true);

        // The keyboard starts in the headlines: move, mark read, open.
        QTest::keyClick(window, Qt::Key_J);
        QCOMPARE(newsList->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_K);
        QCOMPARE(newsList->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(backend.news()->get(0).value("read").toBool(), true);
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(backend.news()->get(0).value("read").toBool(), false);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(opened, QList<QUrl>{QUrl("https://thn.example/2026/12/fixture-1.html")});
        QCOMPARE(backend.news()->get(0).value("read").toBool(), true);
        QTest::keyClick(window, Qt::Key_G, Qt::ShiftModifier);
        QCOMPARE(newsList->property("currentIndex").toInt(), backend.news()->count() - 1);

        // A number goes to its pane, Tab to the next, and A marks a pane read.
        QTest::keyClick(window, Qt::Key_3);
        QCOMPARE(window->property("pane").toString(), QString("kev"));
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_O);
        QCOMPARE(opened.last(), QUrl("https://nvd.nist.gov/vuln/detail/CVE-2026-151754"));

        // Return shows an exploited CVE's details, with FIRST's score. While
        // they are open the keys belong to them: J moves among the links and
        // not the list, Return opens one, and Q closes them, not the app.
        auto *detail = window->findChild<QObject *>("detail");
        QVERIFY(detail);
        const int kevRow = kevList->property("currentIndex").toInt();
        const int opens = opened.size();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(detail->property("opened").toBool());
        QCOMPARE(opened.size(), opens);
        QCOMPARE(window->findChild<QObject *>("detailCve")->property("text").toString(), QString("CVE-2026-151754"));
        QVERIFY(window->findChild<QObject *>("detailAbout")->property("text").toString().contains("OS command injection"));
        QVERIFY(window->findChild<QObject *>("detailEpss")->property("text").toString().startsWith("94.2% likely"));
        QTest::keyClick(window, Qt::Key_C);
        QCOMPARE(copied, QStringList{"CVE-2026-151754"});
        QCOMPARE(window->findChild<QObject *>("detailKeys")->property("text").toString(), QString("Copied CVE-2026-151754"));
        copied.clear();
        QTest::keyClick(window, Qt::Key_J);
        QCOMPARE(kevList->property("currentIndex").toInt(), kevRow);
        QCOMPARE(detail->property("current").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(opened.size(), opens + 1);
        QTest::keyClick(window, Qt::Key_Q);
        QTRY_VERIFY(!detail->property("visible").toBool());
        QVERIFY(backend.detail().isEmpty());
        QVERIFY(window->isVisible());
        // D shows them from any row that names a CVE, and Escape closes them.
        QTest::keyClick(window, Qt::Key_D);
        QTRY_VERIFY(detail->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!detail->property("visible").toBool());
        QVERIFY(backend.detail().isEmpty());

        QTest::keyClick(window, Qt::Key_A);
        QCOMPARE(backend.unreadKev(), 0);
        // The third column goes on to its next pane, which takes its place,
        // and coming back into the column lands on the one it shows.
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(window->property("pane").toString(), QString("intel"));
        QVERIFY(item(root, "intelPane")->isVisible());
        QVERIFY(!item(root, "kevPane")->isVisible());
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(opened.last(), QUrl("https://isc.sans.edu/"));
        QTest::keyClick(window, Qt::Key_2);
        QVERIFY(item(root, "intelPane")->isVisible());
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(window->property("pane").toString(), QString("intel"));
        QTest::keyClick(window, Qt::Key_1);
        QTest::keyClick(window, Qt::Key_Tab, Qt::ShiftModifier);
        QCOMPARE(window->property("pane").toString(), QString("intel"));
        QTest::keyClick(window, Qt::Key_Tab, Qt::ShiftModifier);
        QCOMPARE(window->property("pane").toString(), QString("kev"));
        QTest::keyClick(window, Qt::Key_4);
        QTest::keyClick(window, Qt::Key_1);
        QVERIFY(item(root, "intelPane")->isVisible());
        QTest::keyClick(window, Qt::Key_3);
        QCOMPARE(window->property("pane").toString(), QString("kev"));
        QVERIFY(item(root, "kevPane")->isVisible());

        // A click on another pane's name in the column's title brings it.
        auto *ctfTab = item(root, "kevPane-tab-ctf");
        QVERIFY(ctfTab);
        QCOMPARE(ctfTab->property("text").toString(), QString("CTF"));
        QTRY_VERIFY(ctfTab->x() > item(root, "kevPane-tab-intel")->x());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, ctfTab->mapToScene(QPointF(4, 4)).toPoint());
        QTRY_COMPARE(window->property("pane").toString(), QString("ctf"));
        QVERIFY(item(root, "ctfPane")->isVisible());
        QVERIFY(!item(root, "kevPane")->isVisible());
        QCOMPARE(item(root, "ctfPane-tab-kev")->property("text").toString(), QString("KEV"));
        backend.toggleRead("kev", 0);
        QCOMPARE(item(root, "ctfPane-tab-kev")->property("text").toString(), QString("KEV 1"));
        backend.toggleRead("kev", 0);

        // A click selects a row and brings the keyboard to its pane without
        // opening anything, a double click opens it, and a right click
        // offers the rest, such as marking it unread again.
        auto *ctfList = item(root, "ctfList");
        const QPoint firstCtf = ctfList->mapToScene(QPointF(40, 5)).toPoint();
        const int before = opened.size();
        window->setProperty("cursor", false);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, firstCtf);
        QCOMPARE(window->property("cursor").toBool(), true);
        QCOMPARE(window->property("pane").toString(), QString("ctf"));
        QCOMPARE(ctfList->property("currentIndex").toInt(), 0);
        QCOMPARE(opened.size(), before);
        QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, firstCtf);
        QCOMPARE(opened.size(), before + 1);
        QCOMPARE(opened.last(), QUrl("https://ctftime.org/event/3523/"));
        QTest::keyClick(window, Qt::Key_3);
        QVERIFY(kevList->isVisible());
        const QPoint firstKev = kevList->mapToScene(QPointF(40, 5)).toPoint();
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, firstKev);
        QCOMPARE(window->property("pane").toString(), QString("kev"));
        auto *rowMenu = window->findChild<QObject *>("rowMenu");
        QTRY_VERIFY(rowMenu->property("opened").toBool());
        // While it is open the keys are its own: A marks nothing read.
        QVERIFY(!window->property("keys").toBool());
        auto *menuRead = window->findChild<QQuickItem *>("menuRead");
        QCOMPARE(menuRead->property("text").toString(), QString("Mark unread"));
        QCOMPARE(window->findChild<QQuickItem *>("menuCve")->property("text").toString(), QString("Copy CVE-2026-133146"));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, menuRead->mapToScene(QPointF(10, 10)).toPoint());
        QTRY_VERIFY(!rowMenu->property("visible").toBool());
        QCOMPARE(backend.unreadKev(), 1);

        // C copies the row's link and Shift+C the CVE it names, and the
        // window says which; a CTF names none.
        QTest::keyClick(window, Qt::Key_C, Qt::ShiftModifier);
        QCOMPARE(copied, QStringList{"CVE-2026-133146"});
        QCOMPARE(item(root, "said")->property("text").toString(), QString("Copied CVE-2026-133146"));
        QTest::keyClick(window, Qt::Key_C);
        QCOMPARE(copied.last(), QString("https://nvd.nist.gov/vuln/detail/CVE-2026-133146"));
        QTest::keyClick(window, Qt::Key_5);
        QTest::keyClick(window, Qt::Key_C, Qt::ShiftModifier);
        QCOMPARE(copied.size(), 2);
        QCOMPARE(item(root, "said")->property("text").toString(), QString("This row names no CVE"));
        QTest::keyClick(window, Qt::Key_3);

        // A slash starts a search, which takes the letters the shortcuts
        // would have: the Q in it does not quit.
        QTest::keyClick(window, '/');
        auto *search = item(root, "search");
        QVERIFY(search->hasActiveFocus());
        type(window, "zyxel q");
        QCOMPARE(backend.search(), QString("zyxel q"));
        QCOMPARE(kevList->property("count").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Backspace);
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(kevList->property("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(!search->hasActiveFocus());
        QCOMPARE(backend.search(), QString("zyxel"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.search(), QString());
        QCOMPARE(kevList->property("count").toInt(), 7);

        // F opens the filters with the keyboard in the word field.
        auto *filters = window->findChild<QObject *>("filters");
        QTest::keyClick(window, Qt::Key_F);
        QTRY_VERIFY(filters->property("opened").toBool());
        QTRY_VERIFY(window->findChild<QQuickItem *>("word")->hasActiveFocus());
        type(window, "Fortinet");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.words(), QStringList{"fortinet"});
        // Whether to notify is a checkbox there, on until turned off.
        auto *notify = window->findChild<QObject *>("notify");
        QVERIFY(notify && notify->property("checked").toBool());
        backend.toggleNotify();
        QVERIFY(!notify->property("checked").toBool());
        backend.toggleNotify();
        // Nothing fetched names it, so the header counts nothing; a word
        // that the catalog has is counted there at once.
        QVERIFY(!item(root, "watched")->isVisible());
        backend.addWord("barracuda");
        // The pane was marked read above, and the count is of what is unread.
        QVERIFY(!item(root, "watched")->isVisible());
        backend.toggleRead("kev", backend.kev()->indexOf("kev:CVE-2026-151754"));
        QVERIFY(item(root, "watched")->isVisible());
        QCOMPARE(item(root, "watched")->property("text").toString(), QString("1 on your watchlist · "));
        backend.removeWord("barracuda");
        QVERIFY(!item(root, "watched")->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!filters->property("visible").toBool());
        backend.removeWord("fortinet");

        // Shift+A marks every pane read, where A alone marks the one.
        backend.toggleRead("news", 0);
        backend.toggleRead("kev", 0);
        QVERIFY(backend.unreadNews() + backend.unreadKev() >= 2);
        QTest::keyClick(window, Qt::Key_A, Qt::ShiftModifier);
        QCOMPARE(backend.unreadNews() + backend.unreadVulns() + backend.unreadKev(), 0);

        // S opens the sources: a feed's address is typed in, a bad one is
        // said to be, and the letters typed are not shortcuts.
        QTest::keyClick(window, Qt::Key_S);
        auto *sourcesDialog = window->findChild<QObject *>("sources");
        QTRY_VERIFY(sourcesDialog->property("opened").toBool());
        auto *feedField = window->findChild<QQuickItem *>("feed");
        QTRY_VERIFY(feedField->hasActiveFocus());
        for (const QChar c : QString("squid"))
            QTest::keyClick(window, c.toLatin1());
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(window->isVisible());
        QCOMPARE(window->findChild<QObject *>("feedProblem")->property("text").toString(),
                 QString("A feed's address starts with https:// or http://"));
        feedField->setProperty("text", "https://blog.vendor.example/feed.atom");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(store.list("feeds"), QStringList{"https://blog.vendor.example/feed.atom"});
        QCOMPARE(feedField->property("text").toString(), QString());
        // A row made by a Repeater is found through what it is drawn in.
        auto *krebsBox = item(feedField->parentItem(), "source-krebs");
        QVERIFY(krebsBox && krebsBox->property("checked").toBool());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, krebsBox->mapToScene(QPointF(14, krebsBox->height() / 2)).toPoint());
        QCOMPARE(store.list("sourcesOff"), QStringList{"krebs"});
        backend.toggleSource("krebs");
        backend.removeFeed("https://blog.vendor.example/feed.atom");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!sourcesDialog->property("visible").toBool());

        // The button at the top marks everything read, and goes once all is.
        auto *readAll = item(root, "readAll");
        QVERIFY(readAll && !readAll->isVisible());
        backend.toggleRead("news", 0);
        backend.toggleRead("kev", 0);
        QVERIFY(readAll->isVisible());
        QTRY_VERIFY(readAll->x() > 100);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, readAll->mapToScene(QPointF(6, 6)).toPoint());
        QCOMPARE(backend.unreadNews() + backend.unreadVulns() + backend.unreadKev(), 0);
        QVERIFY(!readAll->isVisible());

        // A vendor's chip stands in the pane once the vendor is turned on.
        auto *ciscoChip = item(root, "chip-cisco");
        QVERIFY(ciscoChip && !ciscoChip->isVisible());
        QVERIFY(item(root, "chip-vendors")->isVisible());
        backend.toggleEcosystem("cisco");
        QVERIFY(ciscoChip->isVisible());
        backend.toggleEcosystem("cisco");
        QVERIFY(!ciscoChip->isVisible());

        // A newer version is said beside the keys, and a click opens its page.
        auto *newer = item(root, "newer");
        QVERIFY(!newer->isVisible());
        QCoreApplication::setApplicationVersion("0.1.0");
        store.setValue("release:latest", "0.2.0");
        backend.reload();
        // It gives way to a message while one is up, and is clicked where
        // the layout has put it.
        QVERIFY(!newer->isVisible());
        window->setProperty("said", "");
        QVERIFY(newer->isVisible());
        QTRY_VERIFY(newer->x() > 100);
        QCOMPARE(newer->property("text").toString(), QString("SecOps 0.2.0 is out"));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, newer->mapToScene(QPointF(4, 4)).toPoint());
        QCOMPARE(opened.last(), QUrl("https://github.com/umibear/secops/releases/latest"));
        // Where the launcher runs this very file, it says what puts the new one there.
        backend.setPinned(true);
        QCOMPARE(newer->property("text").toString(), QString("SecOps 0.2.0 is out · run the new file with --install"));
        backend.setPinned(false);
        QCOMPARE(newer->property("text").toString(), QString("SecOps 0.2.0 is out"));
        QCoreApplication::setApplicationVersion({});
        backend.reload();

        // U leaves out what has been read, and says so where a list is then empty.
        QCOMPARE(backend.unreadKev(), 0);
        QTest::keyClick(window, Qt::Key_U);
        QVERIFY(backend.unreadOnly());
        QCOMPARE(kevList->property("count").toInt(), 0);
        QCOMPARE(kevList->property("emptyText").toString(), QString("nothing unread"));
        QTest::keyClick(window, Qt::Key_U);
        QVERIFY(!backend.unreadOnly());
        QCOMPARE(kevList->property("count").toInt(), 7);

        // The keys along the bottom are clicked as well as pressed.
        backend.toggleRead("kev", 0);
        QCOMPARE(backend.unreadKev(), 1);
        QTest::keyClick(window, Qt::Key_3);
        auto *readKey = item(root, "key-read");
        QVERIFY(readKey && readKey->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, readKey->mapToScene(QPointF(4, 4)).toPoint());
        QCOMPARE(backend.unreadKev(), 0);
        auto *filtersKey = item(root, "key-filters");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, filtersKey->mapToScene(QPointF(4, 4)).toPoint());
        auto *filterDialog = window->findChild<QObject *>("filters");
        QTRY_VERIFY(filterDialog->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!filterDialog->property("visible").toBool());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Narrow, one pane shows at a time and the keys still pick it.
        window->resize(800, 600);
        QTRY_VERIFY(!window->property("wide").toBool());
        QTRY_VERIFY(item(root, "kevPane")->isVisible());
        QVERIFY(!item(root, "newsPane")->isVisible());
        QTest::keyClick(window, Qt::Key_1);
        QVERIFY(item(root, "newsPane")->isVisible());
        QVERIFY(!item(root, "kevPane")->isVisible());

        // A source that cannot be read is named at the bottom.
        network.answer("krebsonsecurity.com/feed/", "down", 503);
        backend.refresh();
        QVERIFY(!item(root, "problems")->isVisible()); // asked a moment ago; not again yet

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(SecOpsTests)
#include "secops_tests.moc"
