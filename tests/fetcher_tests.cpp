#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "fakes.h"
#include "fetcher.h"

class FetcherTests : public QObject {
    Q_OBJECT

private slots:
    void fetchesEverySourceIntoTheStore() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({"npm"});
        QSignalSpy saved(&fetcher, &Fetcher::saved);

        fetcher.fetchDue();
        // Five feeds, the list, one ecosystem, KEV, CTFs and three intel
        // sources, and whether a newer version is out: none is, which is no
        // problem and nothing to save.
        QCOMPARE(network.requests.size(), 13);
        QCOMPARE(saved.size(), 12);
        QCOMPARE(store.value("release:latest"), QString());
        QVERIFY(!fetcher.busy());
        QCOMPARE(fetcher.problems(), QStringList());

        QCOMPARE(store.items("news").size(), 20);
        QCOMPARE(store.items("oss").size(), 15);
        QCOMPARE(store.items("advisory").size(), 5);
        QCOMPARE(store.items("kev").size(), 8);
        QCOMPARE(store.items("ctf").size(), 4);
        QCOMPARE(store.value("intel:infocon"), QString("green"));
        QCOMPARE(store.value("intel:c2"), QString("1"));
        QCOMPARE(QJsonDocument::fromJson(store.value("intel:ports").toUtf8()).array().size(), 6);
        // The ranks asked for are the last whole day's.
        QCOMPARE(store.value("intel:portsDate"), QString("2026-12-17"));
        QCOMPARE(network.asked("isc.sans.edu/api/topports/records/6/2026-12-17"), 1);
        QCOMPARE(network.header("api.github.com", "Accept"), QByteArray("application/vnd.github+json"));
    }

    void asksASourceOnlyWhenItsTurnComes() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({"npm"});

        fetcher.fetchDue();
        network.requests.clear();
        fetcher.fetchDue();
        QCOMPARE(network.requests.size(), 0);
        QCOMPARE(fetcher.nextDueIn(), 30 * 60);

        // Half an hour on, the feeds, the list and infocon are due again.
        now += 30 * 60;
        QCOMPARE(fetcher.nextDueIn(), 0);
        fetcher.fetchDue();
        QCOMPARE(network.requests.size(), 7);
        QCOMPARE(network.asked("www.cisa.gov"), 0);

        // The store remembers across a restart.
        network.requests.clear();
        Fetcher again(&store, &network, [&] { return now; });
        again.setEcosystems({"npm"});
        again.fetchDue();
        QCOMPARE(network.requests.size(), 0);
    }

    void aRefreshAskedForWaitsAMinute() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({});

        fetcher.fetchDue();
        QCOMPARE(network.requests.size(), 12);
        network.requests.clear();
        now += 30;
        fetcher.fetchDue(true);
        QCOMPARE(network.requests.size(), 0);
        now += 30;
        fetcher.fetchDue(true);
        // Everything but whether a newer version is out, which a day settles.
        QCOMPARE(network.requests.size(), 11);
        QCOMPARE(network.asked("api.github.com/repos"), 0);
    }

    void asksOnlyForTheEcosystemsChosen() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });

        fetcher.setEcosystems({"npm", "composer"});
        fetcher.fetchDue();
        QCOMPARE(network.asked("api.github.com/advisories"), 2);
        QCOMPARE(network.asked("api.github.com/advisories?ecosystem=composer&per_page=50"), 1);

        // One turned on later is asked at once, and the others are not asked again.
        network.requests.clear();
        fetcher.setEcosystems({"npm", "composer", "pip"});
        fetcher.fetchDue();
        QCOMPARE(network.requests.size(), 1);
        QCOMPARE(network.asked("api.github.com/advisories?ecosystem=pip"), 1);
    }

    void asksWhetherAnythingIsNew() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({});
        QSignalSpy saved(&fetcher, &Fetcher::saved);

        fetcher.fetchDue();
        QCOMPARE(network.header("www.cisa.gov", "If-None-Match"), QByteArray());
        saved.clear();

        now += 3600;
        network.answer("www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json", {}, 304);
        fetcher.fetchDue();
        QCOMPARE(network.header("www.cisa.gov", "If-None-Match"), QByteArray("\"kev-1\""));
        // Nothing new is not a problem, saves nothing, and loses nothing.
        QCOMPARE(fetcher.problems(), QStringList());
        QCOMPARE(store.items("kev").size(), 8);
        for (const auto &signal : saved)
            QVERIFY(signal.first().toString() != "kev");
        // An address that moves with the clock is always asked in full.
        QCOMPARE(network.header("ctftime.org", "If-None-Match"), QByteArray());
    }

    void aFirstFetchBringsOnlyTheLastWeekUnread() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({"npm"});
        fetcher.fetchDue();

        // Everything is there, and what is older than a week is already read.
        const qint64 week = now - 7 * 24 * 3600;
        for (const char *kind : {"kev", "news", "oss", "advisory"}) {
            for (const Item &item : store.items(kind))
                QCOMPARE(item.read, item.time < week);
        }
        QString old;
        int read = 0;
        for (const Item &item : store.items("kev")) {
            read += item.read;
            if (item.read)
                old = item.id;
        }
        QCOMPARE(store.items("kev").size(), 8);
        QCOMPARE(read, 3);

        // Only the first time: what the user marks unread again stays so
        // when the catalog is next fetched.
        store.setRead({old}, false);
        now += 3601;
        network.answer("www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json", fixture("kev.json"));
        fetcher.fetchDue();
        read = 0;
        for (const Item &item : store.items("kev"))
            read += item.read;
        QCOMPARE(read, 2);
    }

    void saysWhichSourceCouldNotBeRead() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        network.answer("krebsonsecurity.com/feed/", "<html><body>Checking your browser</body></html>", 200, "\"page\"");
        network.answer("therecord.media/feed", "gone", 500);
        network.answer("feodotracker.abuse.ch/downloads/ipblocklist.json", {}, 0);
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({});
        QSignalSpy problems(&fetcher, &Fetcher::problemsChanged);

        fetcher.fetchDue();
        QCOMPARE(fetcher.problems(),
                 (QStringList{"Feodo Tracker: no answer ()", "Krebs on Security: the answer was not what it sends",
                              "The Record: answered with HTTP 500"}));
        QCOMPARE(problems.size(), 3);
        // The other feeds were read all the same.
        QCOMPARE(store.items("news").size(), 12);

        // A page that was not the feed leaves no validator behind, and a
        // source that answers again is no longer a problem. The Record is
        // asked again and fails again; Feodo Tracker's turn has not come.
        now += 30 * 60;
        network.answer("krebsonsecurity.com/feed/", fixture("krebs.xml"));
        fetcher.fetchDue();
        QCOMPARE(network.header("krebsonsecurity.com", "If-None-Match"), QByteArray());
        QCOMPARE(fetcher.problems(),
                 (QStringList{"Feodo Tracker: no answer ()", "The Record: answered with HTTP 500"}));
        QCOMPARE(store.items("news").size(), 16);
    }

    void asksAVendorOnlyWhenItIsTurnedOn() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({"npm"});
        fetcher.fetchDue();
        QCOMPARE(network.asked("sec.cloudapps.cisco.com"), 0);
        QCOMPARE(network.asked("filestore.fortinet.com"), 0);
        QCOMPARE(network.asked("security.paloaltonetworks.com"), 0);

        fetcher.setEcosystems({"npm", "cisco", "paloalto"});
        fetcher.fetchDue();
        QCOMPARE(network.asked("sec.cloudapps.cisco.com"), 1);
        QCOMPARE(network.asked("filestore.fortinet.com"), 0);
        QCOMPARE(network.asked("security.paloaltonetworks.com"), 1);
        QCOMPARE(fetcher.problems(), QStringList());
        int cisco = 0, paloAlto = 0;
        for (const Item &item : store.items("advisory")) {
            cisco += item.source == "cisco" ? 1 : 0;
            paloAlto += item.source == "paloalto" ? 1 : 0;
        }
        QCOMPARE(cisco, 3);
        QCOMPARE(paloAlto, 3);

        // A vendor that turns the app away is left alone for the hour, and named.
        network.answer("security.paloaltonetworks.com/rss.xml", "Access Denied", 403);
        now += 3600;
        fetcher.fetchDue();
        QCOMPARE(fetcher.problems(), QStringList{"Palo Alto Networks: asked us to slow down"});
    }

    void readsTheUsersOwnFeeds() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        network.answer("blog.vendor.example/feed.atom", fixture("atom.xml"));
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        store.setList("ecosystems", {});
        store.setList("feeds", {"https://blog.vendor.example/feed.atom", "https://gone.example/rss"});
        store.setList("sourcesOff", {"krebs", "oss"});
        fetcher.readSettings();

        const Fetcher::Feed feed = Fetcher::custom("https://blog.vendor.example/feed.atom");
        QCOMPARE(feed.code, QString("VENDOR"));
        QCOMPARE(feed.name, QString("blog.vendor.example"));
        QVERIFY(feed.id.startsWith("feed:"));
        QVERIFY(feed.id != Fetcher::custom("https://blog.vendor.example/other.atom").id);
        QCOMPARE(Fetcher::custom("https://www.news.co.uk/feed").code, QString("NEWS"));
        QCOMPARE(Fetcher::custom("http://192.168.1.20:8080/rss").code, QString("192.168.1."));
        QCOMPARE(Fetcher::custom("https://averyveryverylongname.example/rss").code, QString("AVERYVERYV"));
        // What is no address has no name to go by, and is still told apart.
        QCOMPARE(Fetcher::custom("not an address").code, QString());
        QVERIFY(Fetcher::custom("").id != Fetcher::custom("not an address").id);

        fetcher.fetchDue();
        QCOMPARE(network.asked("blog.vendor.example/feed.atom"), 1);
        // A site turned off is not asked at all.
        QCOMPARE(network.asked("krebsonsecurity.com"), 0);
        QCOMPARE(network.asked("seclists.org"), 0);
        QCOMPARE(store.items("oss").size(), 0);
        QStringList vendors;
        for (const Item &item : store.items("news"))
            if (item.source == "VENDOR")
                vendors << item.url;
        QCOMPARE(vendors.size(), 2);
        // One that does not answer is named by its host.
        QCOMPARE(fetcher.problems(), QStringList{"gone.example: no answer (no route)"});

        // Taken away, it is neither asked again nor a problem; turned back
        // on, a site is asked at once.
        network.requests.clear();
        now += 3600;
        fetcher.setFeeds({"https://blog.vendor.example/feed.atom"});
        fetcher.setOff({"oss"});
        QCOMPARE(fetcher.problems(), QStringList());
        fetcher.fetchDue();
        QCOMPARE(network.asked("gone.example"), 0);
        QCOMPARE(network.asked("blog.vendor.example"), 1);
        QCOMPARE(network.asked("krebsonsecurity.com"), 1);
        QCOMPARE(network.asked("seclists.org"), 0);
    }

    void noFeedWritesOverAnothersRow() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        store.setList("ecosystems", {"cisco"});
        fetcher.readSettings();
        fetcher.fetchDue();
        const int advisories = store.items("advisory").size();
        const int posts = store.items("oss").size();
        QVERIFY(advisories > 0 && posts > 0);
        const Item advisory = store.items("advisory").first();
        const Item post = store.items("oss").first();

        // A feed of the user's lists the links of an advisory and of a post
        // on the mailing list as headlines of its own.
        const QByteArray hostile = "<rss><channel>"
            "<item><title>Nothing to see</title><link>" + advisory.url.toUtf8() + "</link><pubDate>Fri, 18 Dec 2026 07:00:00 +0000</pubDate></item>"
            "<item><title>Nor here</title><link>" + post.url.toUtf8() + "</link><pubDate>Fri, 18 Dec 2026 07:00:00 +0000</pubDate></item>"
            "</channel></rss>";
        network.answer("hostile.example/rss", hostile);
        store.setList("feeds", {"https://hostile.example/rss"});
        fetcher.readSettings();
        fetcher.fetchDue();

        // Its headlines are rows of their own, and the others are untouched.
        QCOMPARE(store.items("advisory").size(), advisories);
        QCOMPARE(store.items("oss").size(), posts);
        QCOMPARE(store.items("advisory").first().title, advisory.title);
        QCOMPARE(store.items("oss").first().title, post.title);
        int own = 0;
        for (const Item &item : store.items("news"))
            own += item.source == "HOSTILE";
        QCOMPARE(own, 2);
    }

    void adoptsTheRowsOfAnOlderStore() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        network.answer("blog.vendor.example/feed.atom", fixture("atom.xml"));
        qint64 now = fixtureMorning();
        store.setList("ecosystems", {"cisco"});
        store.setList("feeds", {"https://blog.vendor.example/feed.atom"});
        {
            Fetcher fetcher(&store, &network, [&] { return now; });
            fetcher.readSettings();
            fetcher.fetchDue();
        }
        // As a version before this one left it: every such row by its link
        // alone, and here all of them read.
        QList<Item> before;
        for (const char *kind : {"news", "oss", "advisory"}) {
            before << store.items(kind);
            store.removeAllBut(kind, {});
        }
        QStringList links;
        for (Item &item : before) {
            if (item.id.contains(' '))
                item.id = item.url;
            links << item.id;
        }
        store.save(before);
        store.setRead(links, true);
        store.setValue("rows", "");
        const int headlines = store.items("news").size();

        // Opened by this version, every row is still the row it was: read,
        // one of each, and no news to anyone when its source is next asked.
        network.answer("seclists.org/rss/oss-sec.rss", fixture("oss.xml"));
        Fetcher fetcher(&store, &network, [&] { return now; });
        QList<Item> arrived;
        connect(&fetcher, &Fetcher::arrived, this, [&](const QList<Item> &items) { arrived << items; });
        fetcher.readSettings();
        now += 3601;
        fetcher.fetchDue();
        QCOMPARE(arrived.size(), 0);
        QCOMPARE(store.items("news").size(), headlines);
        for (const char *kind : {"news", "oss", "advisory"}) {
            for (const Item &item : store.items(kind)) {
                QVERIFY2(item.id.contains(' '), qPrintable(item.id));
                QVERIFY2(item.read, qPrintable(item.id));
            }
        }
    }

    void asksOnceADayWhetherANewerVersionIsOut() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({});
        const QString releases = "api.github.com/repos/umibear/secops/releases/latest";

        fetcher.fetchDue();
        QCOMPARE(network.asked(releases), 1);
        QCOMPARE(fetcher.problems(), QStringList());
        now += 6 * 3600;
        fetcher.fetchDue();
        QCOMPARE(network.asked(releases), 1);

        QSignalSpy saved(&fetcher, &Fetcher::saved);
        network.answer(releases, fixture("release.json"));
        now += 18 * 3600;
        fetcher.fetchDue();
        QCOMPARE(network.asked(releases), 2);
        QCOMPARE(store.value("release:latest"), QString("0.2.0"));
        QVERIFY(saved.contains(QVariantList{"release"}));

        // An answer that is no release is said, and the last one known stays.
        network.answer(releases, "<html>Sign in</html>");
        now += 24 * 3600;
        fetcher.fetchDue();
        QVERIFY(fetcher.problems().contains("GitHub releases: the answer was not what it sends"));
        QCOMPARE(store.value("release:latest"), QString("0.2.0"));
    }

    void staysAwayFromASourceThatSaidToSlowDown() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        network.answer("api.github.com/advisories", "{\"message\": \"API rate limit exceeded\"}", 403);
        network.answer("api.github.com/advisories?ecosystem=npm", "{\"message\": \"API rate limit exceeded\"}", 403);
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({"npm"});

        fetcher.fetchDue();
        QCOMPARE(fetcher.problems(), QStringList{"GitHub Advisories (npm): asked us to slow down"});

        // Asking for a refresh does not go back before the hour is up.
        now += 59 * 60;
        network.requests.clear();
        fetcher.fetchDue(true);
        QCOMPARE(network.asked("api.github.com/advisories"), 0);
        now += 60;
        fetcher.fetchDue(true);
        QCOMPARE(network.asked("api.github.com/advisories"), 1);
    }

    void aDateAheadOfTheClockIsBroughtBack() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.answer("feeds.feedburner.com/TheHackersNews",
                       "<rss><channel><item><title>From the future</title><link>https://example.com/f</link>"
                       "<pubDate>Fri, 01 Jan 2100 00:00:00 GMT</pubDate></item></channel></rss>");
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.fetchDue();
        QCOMPARE(store.items("news").size(), 1);
        QCOMPARE(store.items("news").first().time, now);
    }

    void forgetsTheCtfsThatAreGone() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        FakeTransport network;
        network.serveFixtures();
        qint64 now = fixtureMorning();
        Fetcher fetcher(&store, &network, [&] { return now; });
        fetcher.setEcosystems({});
        fetcher.fetchDue();
        QCOMPARE(store.items("ctf").size(), 4);

        // The events asked for reach ten days back, to keep the ones under way.
        QCOMPARE(network.asked(QString("ctftime.org/api/v1/events/?limit=40&start=%1&finish=%2")
                                   .arg(now - 10 * 86400).arg(now + 14 * 86400)),
                 1);

        now += 3 * 3600;
        network.answer("ctftime.org/api/v1/events/", "[]");
        fetcher.fetchDue();
        QCOMPARE(store.items("ctf").size(), 0);

        // An error page forgets nothing.
        Item event;
        event.id = "ctf:1";
        event.kind = "ctf";
        store.save({event});
        now += 3 * 3600;
        network.answer("ctftime.org/api/v1/events/", "<html>down</html>");
        fetcher.fetchDue();
        QCOMPARE(store.items("ctf").size(), 1);
    }
};

QTEST_MAIN(FetcherTests)
#include "fetcher_tests.moc"
