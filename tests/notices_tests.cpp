#include <QDBusConnection>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "announcer.h"
#include "backend.h"
#include "background.h"
#include "fakes.h"
#include "notices.h"
#include "translator.h"

namespace {

const QString catalog = "www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json";

// A store that has been filled once, a network to change, and a clock to move.
struct Desk {
    QTemporaryDir dir;
    Store store{dir.filePath("secops.db")};
    FakeTransport network;
    qint64 now = fixtureMorning();
    Fetcher fetcher{&store, &network, [this] { return now; }};
    FakeNotices notices;
    Announcer announcer{&store, &fetcher};

    Desk() {
        network.serveFixtures();
        fetcher.setEcosystems({"npm"});
        announcer.setNotices(&notices);
        fetcher.fetchDue();
    }

    // An hour on, every source is due again.
    void fetchLater() {
        now += 3601;
        fetcher.fetchDue();
    }
};

} // namespace

// A notification service that keeps what it was asked to show.
class Service : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")

public:
    QStringList capabilities{"body"};
    QList<QVariantList> shown;

public slots:
    QStringList GetCapabilities() { return capabilities; }
    uint Notify(const QString &app, uint replaces, const QString &icon, const QString &summary, const QString &body,
                const QStringList &actions, const QVariantMap &hints, int timeout) {
        shown << QVariantList{app, replaces, icon, summary, body, actions, hints, timeout};
        return uint(shown.size());
    }
};

class NoticesTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<Translator> m_translator;
    QDBusConnection m_bus{"unset"};
    QString m_service;

private slots:
    void initTestCase() {
        // English from the app's own catalog, so "1 CVE" is not "1 CVEs".
        m_translator = std::make_unique<Translator>(m_dir.path() + "/language");
        QCoreApplication::installTranslator(m_translator.get());
        QVERIFY2(QDBusConnection::sessionBus().isConnected(), "the tests need a session bus: bin/test starts one");
        m_bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "notifications");
        m_service = "org.secops.tests.n" + QString::number(QCoreApplication::applicationPid());
        QVERIFY(m_bus.registerService(m_service));
    }

    void cleanup() { m_bus.unregisterObject("/org/freedesktop/Notifications"); }

    void aFirstFetchIsNotNews() {
        Desk desk;
        // The whole catalog and a week of headlines arrived, and none is announced.
        QVERIFY(desk.store.items("kev").size() > 0);
        QCOMPARE(desk.notices.shown.size(), 0);
        // Nor is anything when the same answers come again.
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 0);
    }

    void tellsOfANewlyExploitedCve() {
        Desk desk;
        desk.network.answer(catalog, kevWith({"CVE-2026-160001"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"2\"");
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 1);
        QCOMPARE(desk.notices.shown.first().title, QString("1 CVE newly exploited in the wild"));
        QCOMPARE(desk.notices.shown.first().lines, QStringList{"CVE-2026-160001 · Fortinet FortiOS"});
        // Once: it is known now.
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 1);
    }

    void saysHowManyMore() {
        Desk desk;
        QStringList cves;
        for (int i = 1; i <= 6; ++i)
            cves << QString("CVE-2026-16000%1").arg(i);
        desk.network.answer(catalog, kevWith(cves, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"2\"");
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 1);
        const Notice notice = desk.notices.shown.first();
        QCOMPARE(notice.title, QString("6 CVEs newly exploited in the wild"));
        QCOMPARE(notice.lines.size(), 5);
        QCOMPARE(notice.lines.last(), QString("and 2 more"));
    }

    void anOldEntryListedLateIsNotNews() {
        Desk desk;
        desk.network.answer(catalog, kevWith({"CVE-2019-0001"}, "Fortinet", "FortiOS", "2026-11-01"), 200, "\"2\"");
        desk.fetchLater();
        QCOMPARE(desk.store.items("kev").size(), 9);
        QCOMPARE(desk.notices.shown.size(), 0);
    }

    void tellsOfWhatIsNewOnTheWatchlist() {
        Desk desk;
        desk.store.setList("words", {"fortinet", "vite"});
        // Two new headlines, one of which names a watched word.
        desk.network.answer("feeds.feedburner.com/TheHackersNews",
                            feedWith("thn.xml", "FORTINET Patches a Firewall Flaw &lt;b&gt;", "https://thn.example/new-1.html"));
        desk.network.answer("krebsonsecurity.com/feed/",
                            feedWith("krebs.xml", "A Quiet Week for Everyone Else", "https://krebs.example/new-2"));
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 1);
        QCOMPARE(desk.notices.shown.first().title, QString("1 new on your watchlist"));
        // The title as the feed wrote it, markup and all, for the desktop to show as text.
        QCOMPARE(desk.notices.shown.first().lines, QStringList{"FORTINET Patches a Firewall Flaw <b>"});
    }

    void anEcosystemTurnedOnLaterIsNotNews() {
        Desk desk;
        desk.store.setList("words", {"vite"});
        // Python's advisories arrive for the first time, a backlog like any other.
        QByteArray advisories = fixture("advisories-npm.json");
        advisories.replace("GHSA-p4f5", "GHSA-zzzz");
        QVERIFY(advisories.contains("GHSA-zzzz"));
        desk.network.answer("api.github.com/advisories?ecosystem=pip", advisories);
        desk.fetcher.setEcosystems({"npm", "pip"});
        desk.fetchLater();
        QVERIFY(desk.store.items("advisory").size() > 5);
        QCOMPARE(desk.notices.shown.size(), 0);

        // What it adds after that is, by its package.
        advisories.replace("GHSA-zzzz", "GHSA-yyyy");
        desk.network.answer("api.github.com/advisories?ecosystem=pip", advisories);
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 1);
        QCOMPARE(desk.notices.shown.first().title, QString("1 new on your watchlist"));
        QVERIFY(desk.notices.shown.first().lines.first().startsWith("vite · "));
    }

    void staysQuietWhenToldTo() {
        Desk desk;
        QVERIFY(desk.announcer.enabled());
        desk.announcer.setEnabled(false);
        desk.network.answer(catalog, kevWith({"CVE-2026-160001"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"2\"");
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 0);
        // The choice is kept in the store.
        Announcer another(&desk.store, &desk.fetcher);
        QVERIFY(!another.enabled());

        // And while the user is looking: what came then is not told later.
        desk.announcer.setEnabled(true);
        desk.announcer.setWatching(true);
        desk.network.answer(catalog, kevWith({"CVE-2026-160001", "CVE-2026-160002"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"3\"");
        desk.fetchLater();
        desk.announcer.setWatching(false);
        desk.fetchLater();
        QCOMPARE(desk.notices.shown.size(), 0);
    }

    void fetchesWithNoWindow() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        FakeNotices notices;
        qint64 now = fixtureMorning();
        const Clock clock = [&] { return now; };

        // The first run fills the store with the ecosystems the app starts with.
        QCOMPARE(Background::fetch(&store, &network, &notices, clock), QStringList());
        QCOMPARE(store.items("kev").size(), 8);
        QCOMPARE(network.asked("api.github.com/advisories"), Fetcher::defaultEcosystems().size());
        QCOMPARE(notices.shown.size(), 0);

        // Run again at once, nothing is due and nothing is asked.
        const int asked = network.requests.size();
        QCOMPARE(Background::fetch(&store, &network, &notices, clock), QStringList());
        QCOMPARE(network.requests.size(), asked);

        // Later it tells of what is new, asks for the ecosystems the user
        // chose, and names a source that is down.
        now += 3601;
        store.setList("ecosystems", {"npm"});
        network.answer(catalog, kevWith({"CVE-2026-160001"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"2\"");
        network.answer("feodotracker.abuse.ch/downloads/ipblocklist.json", "down", 503);
        const QStringList problems = Background::fetch(&store, &network, &notices, clock);
        QCOMPARE(problems.size(), 1);
        QVERIFY2(problems.first().contains("503"), qPrintable(problems.first()));
        QCOMPARE(notices.shown.size(), 1);
        QCOMPARE(network.asked("api.github.com/advisories?ecosystem=composer"), 1);
        QCOMPARE(network.asked("api.github.com/advisories?ecosystem=npm"), 2);
    }

    void saysWhatIsWaiting() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        qint64 now = fixtureMorning();
        const Clock clock = [&] { return now; };
        // An empty store has nothing waiting and no level yet.
        QJsonObject status = QJsonDocument::fromJson(Background::status(&store, clock)).object();
        QCOMPARE(status.value("exploited").toInt(), 0);
        QCOMPARE(status.value("level").toString(), QString());

        FakeTransport network;
        network.serveFixtures();
        FakeNotices notices;
        Background::fetch(&store, &network, &notices, clock);
        store.setList("words", {"barracuda"});
        const QByteArray line = Background::status(&store, clock);
        QVERIFY(!line.contains('\n'));
        status = QJsonDocument::fromJson(line).object();
        // The numbers the window shows for the same store.
        Backend backend(&store, &network, clock);
        QCOMPARE(status.value("level").toString(), QString("green"));
        QCOMPARE(status.value("exploited").toInt(), 5);
        QCOMPARE(status.value("exploited").toInt(), backend.unreadKev());
        QCOMPARE(status.value("headlines").toInt(), backend.unreadNews());
        QCOMPARE(status.value("advisories").toInt(), backend.unreadVulns());
        QCOMPARE(status.value("watched").toInt(), 1);
        // Reading it asked nobody anything.
        const int asked = network.requests.size();
        Background::status(&store, clock);
        QCOMPARE(network.requests.size(), asked);
    }

    void showsANoticeOnTheDesktop() {
        Service service;
        QVERIFY(m_bus.registerObject("/org/freedesktop/Notifications", &service, QDBusConnection::ExportAllSlots));
        DesktopNotices notices(m_service);
        QSignalSpy idle(&notices, &DesktopNotices::idle);
        QVERIFY(!notices.busy());
        notices.show({"2 CVEs newly exploited", {"CVE-1 · A <b>bold</b> vendor", "CVE-2 · R&D"}});
        notices.show({"1 new on your watchlist", {"second"}});
        QVERIFY(notices.busy());
        QTRY_COMPARE(service.shown.size(), 2);
        QTRY_VERIFY(!notices.busy());
        QVERIFY(idle.size() >= 1);

        const QVariantList first = service.shown.first();
        QCOMPARE(first.at(0).toString(), QString("SecOps"));
        QCOMPARE(first.at(1).toUInt(), 0u);
        QCOMPARE(first.at(2).toString(), QString("secops"));
        QCOMPARE(first.at(3).toString(), QString("2 CVEs newly exploited"));
        // This service shows a body as the text it is, so it gets the text.
        QCOMPARE(first.at(4).toString(), QString("CVE-1 · A <b>bold</b> vendor\nCVE-2 · R&D"));
        QCOMPARE(first.at(5).toStringList(), QStringList());
        QCOMPARE(first.at(6).toMap().value("desktop-entry").toString(), QString("secops"));
        QCOMPARE(first.at(7).toInt(), -1);
        // In the order they were handed in.
        QCOMPARE(service.shown.last().at(3).toString(), QString("1 new on your watchlist"));
    }

    void escapesForAServiceThatReadsMarkup() {
        Service service;
        service.capabilities = {"actions", "body", "body-markup"};
        QVERIFY(m_bus.registerObject("/org/freedesktop/Notifications", &service, QDBusConnection::ExportAllSlots));
        DesktopNotices notices(m_service);
        notices.show({"A <i>title</i> & more", {"<a href=\"https://evil.example\">click</a>", "R&D"}});
        QTRY_COMPARE(service.shown.size(), 1);
        // The title is always plain text; the body would be read as markup.
        QCOMPARE(service.shown.first().at(3).toString(), QString("A <i>title</i> & more"));
        QCOMPARE(service.shown.first().at(4).toString(),
                 QString("&lt;a href=&quot;https://evil.example&quot;&gt;click&lt;/a&gt;\nR&amp;D"));
        // Later ones go straight out, escaped the same.
        QTRY_VERIFY(!notices.busy());
        notices.show({"next", {"<b>"}});
        QTRY_COMPARE(service.shown.size(), 2);
        QCOMPARE(service.shown.last().at(4).toString(), QString("&lt;b&gt;"));
    }

    void aDesktopWithoutNotificationsShowsNone() {
        DesktopNotices notices("org.secops.tests.nobody" + QString::number(QCoreApplication::applicationPid()));
        QSignalSpy idle(&notices, &DesktopNotices::idle);
        notices.show({"nobody hears", {"this"}});
        QTRY_VERIFY(!notices.busy());
        QCOMPARE(idle.size(), 1);
        // A service that starts later is found: the next notice asks again.
        Service service;
        DesktopNotices late(m_service);
        late.show({"too early", {}});
        QTRY_VERIFY(!late.busy());
        QVERIFY(m_bus.registerObject("/org/freedesktop/Notifications", &service, QDBusConnection::ExportAllSlots));
        late.show({"heard", {}});
        QTRY_COMPARE(service.shown.size(), 1);
        QCOMPARE(service.shown.first().at(3).toString(), QString("heard"));
    }
};

QTEST_MAIN(NoticesTests)
#include "notices_tests.moc"
