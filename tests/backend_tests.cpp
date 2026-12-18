#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "fakes.h"

namespace {

// A store, a played-back network and a clock at the fixtures' morning, with
// everything fetched once.
struct Desk {
    QTemporaryDir dir;
    Store store{dir.filePath("secops.db")};
    FakeTransport network;
    qint64 now = fixtureMorning();
    QList<QUrl> opened;
    std::unique_ptr<Backend> backend;

    explicit Desk(bool fetch = true) {
        network.serveFixtures();
        reopen();
        if (fetch)
            backend->refresh();
    }

    // The app closed and started again, on the same store.
    void reopen() {
        backend = std::make_unique<Backend>(&store, &network, [this] { return now; });
        backend->setOpener([this](const QUrl &url) { opened << url; });
    }
};

QStringList column(RowModel *model, const QString &name) {
    QStringList values;
    for (const QVariantMap &row : model->rows())
        values << row.value(name).toString();
    return values;
}

int rowOf(RowModel *model, const QString &key) {
    const int index = model->indexOf(key);
    Q_ASSERT(index >= 0);
    return index;
}

const QString jena = "oss:apache jena fuseki";
const QString dirtyWrap = "oss:cve-2026-145930 \"dirty wrap\"";

} // namespace

class BackendTests : public QObject {
    Q_OBJECT

private slots:
    void startsEmptyAndFillsFromTheNetwork() {
        Desk desk(false);
        QCOMPARE(desk.backend->news()->count(), 0);
        QCOMPARE(desk.backend->infocon(), QString());
        QCOMPARE(desk.backend->botnets(), -1);
        QCOMPARE(desk.backend->storeError(), QString());

        desk.backend->refresh();
        QVERIFY(desk.backend->news()->count() > 0);
        QCOMPARE(desk.backend->kev()->count(), 7); // the eighth was added in 2021
        QCOMPARE(desk.backend->kevTotal(), 8);
        QCOMPARE(desk.backend->kevWeek(), 5);
        // Two of the seven are older than a week, and a first fetch brings those read.
        QCOMPARE(desk.backend->unreadKev(), 5);
        QCOMPARE(desk.backend->infocon(), QString("green"));
        QCOMPARE(desk.backend->botnets(), 1);
        QCOMPARE(desk.backend->portsDate(), QString("2026-12-17"));
        QCOMPARE(desk.backend->ports().size(), 6);
        QCOMPARE(desk.backend->ports().first().toMap().value("port").toInt(), 23);
        QCOMPARE(desk.backend->ports().first().toMap().value("share").toDouble(), 1.0);
        QVERIFY(desk.backend->ports().last().toMap().value("share").toDouble() < 0.5);
        QCOMPARE(desk.backend->problems(), QStringList());
    }

    void showsTheHeadlinesOnTheChosenTopics() {
        Desk desk;
        Backend &backend = *desk.backend;
        // The week's headlines, eighteen of the twenty (two of Krebs's are
        // older), and the mailing list's eleven rows.
        QCOMPARE(backend.headlines(), 29);
        QCOMPARE(backend.topics(), (QStringList{"linux", "network", "web"}));

        // A headline shows for a word of a topic that is on, as a whole word:
        // "Firewall" is on network, and "Hackers" is not "rce".
        const QStringList titles = column(backend.news(), "title");
        QVERIFY(titles.contains("Vendor Warns of Exploitation Attempts Against Its Firewall Management Console"));
        QVERIFY(!titles.contains("Regulator Fines a Video App a Record €1.91 Billion Over Its Design"));
        QVERIFY(backend.headlinesShown() < backend.headlines());
        // The mailing list always shows.
        QCOMPARE(column(backend.news(), "kind").count("oss"), 11);

        for (const QString &topic : backend.topics())
            backend.toggleTopic(topic);
        QCOMPARE(backend.topics(), QStringList());
        QCOMPARE(backend.headlinesShown(), 29);
        QVERIFY(column(backend.news(), "title").contains("Regulator Fines a Video App a Record €1.91 Billion Over Its Design"));

        // Newest first, whatever feed it came from.
        qint64 last = std::numeric_limits<qint64>::max();
        for (const QVariantMap &row : backend.news()->rows()) {
            QVERIFY(row.value("t").toLongLong() <= last);
            last = row.value("t").toLongLong();
        }
        backend.toggleTopic("no such topic");
        QCOMPARE(backend.topics(), QStringList());
    }

    void showsTheHeadlinesWithTheUsersWords() {
        Desk desk;
        Backend &backend = *desk.backend;
        for (const QString &topic : backend.topics())
            backend.toggleTopic(topic);
        QSignalSpy filters(&backend, &Backend::filtersChanged);

        QVERIFY(backend.addWord("  Video App "));
        QCOMPARE(backend.words(), QStringList{"video app"});
        QCOMPARE(filters.size(), 1);
        QCOMPARE(column(backend.news(), "kind").count("news"), 1);

        // Not twice, and not something a headline could not be matched by.
        QVERIFY(!backend.addWord("video app"));
        QVERIFY(!backend.addWord(""));
        QVERIFY(!backend.addWord("a|b"));
        QVERIFY(!backend.addWord("(.*)"));
        QVERIFY(!backend.addWord(QString(41, 'a')));
        // A dot in a word is a dot.
        QVERIFY(backend.addWord("1.91"));
        QCOMPARE(column(backend.news(), "kind").count("news"), 1);

        backend.removeWord("video app");
        backend.removeWord("1.91");
        QCOMPARE(backend.words(), QStringList());
        QCOMPARE(backend.headlinesShown(), 29);
    }

    void foldsTheMailingListByThreadAndProject() {
        Desk desk;
        Backend &backend = *desk.backend;
        // Fifteen posts: two threads with replies, and one project with two CVEs.
        QCOMPARE(column(backend.news(), "kind").count("oss"), 11);

        // A reply and its post are one row, which is not a group.
        const QVariantMap node = backend.news()->get(rowOf(backend.news(), "oss:node.js 26 is vulnerable to rce"));
        QCOMPARE(node.value("title").toString(), QString("Node.js 26 is vulnerable to RCE"));
        QCOMPARE(node.value("replies").toInt(), 1);
        QCOMPARE(node.value("group").toBool(), false);
        QCOMPARE(node.value("src").toString(), QString("OSS-SEC"));
        // Its link is the newest post's: the reply.
        QCOMPARE(node.value("ids").toStringList().size(), 1);

        const QVariantMap wrap = backend.news()->get(rowOf(backend.news(), dirtyWrap));
        QCOMPARE(wrap.value("replies").toInt(), 2);
        QCOMPARE(wrap.value("group").toBool(), false);

        // Two CVEs of one project are one row that unfolds, as bad as its worst.
        const QVariantMap group = backend.news()->get(rowOf(backend.news(), jena));
        QCOMPARE(group.value("group").toBool(), true);
        QCOMPARE(group.value("open").toBool(), false);
        QCOMPARE(group.value("project").toString(), QString("Apache Jena Fuseki"));
        QCOMPARE(group.value("cves").toInt(), 2);
        QCOMPARE(group.value("count").toInt(), 2);
        QCOMPARE(group.value("sev").toString(), QString("critical"));
        QCOMPARE(group.value("rank").toInt(), 4);
        QCOMPARE(group.value("unread").toInt(), 2);
        QCOMPARE(group.value("rest").toString(), QString("SHACL SERVICE check bypass in Fuseki 6.3.0"));
    }

    void unfoldsAGroupInPlace() {
        Desk desk;
        Backend &backend = *desk.backend;
        const int before = backend.news()->count();
        const int at = rowOf(backend.news(), jena);
        QSignalSpy reset(backend.news(), &RowModel::modelReset);

        backend.activate("news", at);
        QCOMPARE(desk.opened.size(), 0);
        QCOMPARE(backend.news()->count(), before + 2);
        QCOMPARE(backend.news()->get(at).value("open").toBool(), true);
        const QVariantMap child = backend.news()->get(at + 1);
        QCOMPARE(child.value("child").toBool(), true);
        QCOMPARE(child.value("title").toString(),
                 QString("CVE-2026-150738: Apache Jena Fuseki: SHACL SERVICE check bypass in Fuseki 6.3.0"));
        QCOMPARE(child.value("sev").toString(), QString("important"));
        QCOMPARE(backend.news()->get(at + 2).value("sev").toString(), QString("critical"));
        // The list was added to, not built again, so it keeps its place.
        QCOMPARE(reset.size(), 0);

        // Opening one of the two leaves the group half read.
        backend.activate("news", at + 1);
        QCOMPARE(desk.opened.size(), 1);
        QCOMPARE(desk.opened.first().host(), QString("seclists.org"));
        QCOMPARE(backend.news()->get(at + 1).value("read").toBool(), true);
        QCOMPARE(backend.news()->get(at).value("unread").toInt(), 1);
        QCOMPARE(backend.news()->get(at).value("read").toBool(), false);

        backend.activate("news", at);
        QCOMPARE(backend.news()->count(), before);
        QCOMPARE(backend.news()->get(at).value("open").toBool(), false);
    }

    void opensAHeadlineAndRemembersItWasRead() {
        Desk desk;
        Backend &backend = *desk.backend;
        const QString link = "https://thn.example/2026/12/fixture-1.html";
        backend.toggleTopic("linux");
        backend.toggleTopic("network");
        backend.toggleTopic("web");
        const int at = rowOf(backend.news(), link);
        const int unread = backend.unreadNews();
        // The fixtures' morning: everything unread is from the last day or
        // older, and the count of the new only looks at the day.
        QVERIFY(backend.fresh() > 0);
        QVERIFY(backend.fresh() < unread);

        backend.activate("news", at);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl(link)});
        QCOMPARE(backend.news()->get(at).value("read").toBool(), true);
        QCOMPARE(backend.unreadNews(), unread - 1);

        backend.toggleRead("news", at);
        QCOMPARE(backend.news()->get(at).value("read").toBool(), false);
        backend.toggleRead("news", at);

        // Read stays read when the feed is fetched again, and after a restart.
        desk.now += 3600;
        backend.refresh();
        QCOMPARE(backend.news()->get(rowOf(backend.news(), link)).value("read").toBool(), true);
        desk.reopen();
        QCOMPARE(desk.backend->topics(), QStringList());
        QCOMPARE(desk.backend->news()->get(rowOf(desk.backend->news(), link)).value("read").toBool(), true);

        // Nothing happens for a row that is not there, or a pane that is not one.
        desk.backend->activate("news", 9999);
        desk.backend->activate("nope", 0);
        desk.backend->toggleRead("news", -1);
        QCOMPARE(desk.opened.size(), 1);
    }

    void marksAWholeListRead() {
        Desk desk;
        Backend &backend = *desk.backend;
        QVERIFY(backend.unreadNews() > 0);
        backend.markAllRead("news");
        QCOMPARE(backend.unreadNews(), 0);
        QCOMPARE(backend.fresh(), 0);
        // The groups' folded posts are read too.
        QCOMPARE(backend.news()->get(rowOf(backend.news(), jena)).value("unread").toInt(), 0);
        // Only that list.
        QCOMPARE(backend.unreadKev(), 5);

        backend.markAllRead("kev");
        QCOMPARE(backend.unreadKev(), 0);
        backend.toggleRead("kev", 0);
        QCOMPARE(backend.unreadKev(), 1);
    }

    void aReplyBringsAThreadBack() {
        Desk desk;
        Backend &backend = *desk.backend;
        const QString key = "oss:apache pinot 1.6.1 fixes 24 vulnerabilities including code execution and authorization bypasses";
        backend.toggleRead("news", rowOf(backend.news(), key));
        QCOMPARE(backend.news()->get(rowOf(backend.news(), key)).value("read").toBool(), true);

        desk.now += 1800;
        desk.network.answer(
            "seclists.org/rss/oss-sec.rss",
            "<rss><channel><item><title>Re: Apache Pinot 1.6.1 fixes 24 vulnerabilities including code execution "
            "and authorization bypasses</title><link>https://seclists.org/oss-sec/2026/q4/1300</link>"
            "<description>Severity: high</description><pubDate>Fri, 18 Dec 2026 08:10:00 GMT</pubDate>"
            "</item></channel></rss>");
        backend.refresh();
        const QVariantMap row = backend.news()->get(rowOf(backend.news(), key));
        QCOMPARE(row.value("read").toBool(), false);
        QCOMPARE(row.value("replies").toInt(), 1);
        QCOMPARE(row.value("url").toString(), QString("https://seclists.org/oss-sec/2026/q4/1300"));
        QCOMPARE(row.value("sev").toString(), QString("high"));
        // The newest post put it at the top.
        QCOMPARE(rowOf(backend.news(), key), 0);
    }

    void showsAdvisoriesAPackageARow() {
        Desk desk;
        Backend &backend = *desk.backend;
        // Five npm advisories: one critical, two high, two medium. The
        // medium ones stay out until asked for.
        QCOMPARE(backend.ecosystems(), (QStringList{"composer", "npm"}));
        QCOMPARE(backend.allSeverities(), false);
        QCOMPARE(backend.vulns()->count(), 3);
        const QVariantMap vite = backend.vulns()->get(0);
        QCOMPARE(vite.value("key").toString(), QString("adv:npm:vite"));
        QCOMPARE(vite.value("eco").toString(), QString("NODE"));
        QCOMPARE(vite.value("pkg").toString(), QString("vite"));
        QCOMPARE(vite.value("sev").toString(), QString("critical"));
        QCOMPARE(vite.value("id").toString(), QString("CVE-2026-140097"));
        QCOMPARE(vite.value("fixed").toString(), QString("8.3.7"));
        QCOMPARE(vite.value("group").toBool(), false);
        QCOMPARE(backend.unreadVulns(), 3);

        backend.toggleAllSeverities();
        QCOMPARE(backend.allSeverities(), true);
        QVERIFY(backend.vulns()->count() > 3);
        backend.toggleAllSeverities();

        // An ecosystem turned off is not shown, and one turned on is asked for.
        desk.backend->start();
        desk.network.requests.clear();
        backend.toggleEcosystem("npm");
        QCOMPARE(backend.vulns()->count(), 0);
        QCOMPARE(desk.network.asked("api.github.com"), 0);
        backend.toggleEcosystem("pip");
        QCOMPARE(desk.network.asked("api.github.com/advisories?ecosystem=pip"), 1);
        backend.toggleEcosystem("cobol");
        QCOMPARE(backend.ecosystems(), (QStringList{"composer", "pip"}));
        QCOMPARE(backend.ecosystemList().size(), 6);
        QCOMPARE(backend.ecosystemList().first().toMap().value("label").toString(), QString("PHP"));
    }

    void foldsAPackagesAdvisories() {
        Desk desk;
        Backend &backend = *desk.backend;
        backend.toggleAllSeverities();
        // Two advisories were fixed in the same release of one package.
        int at = -1;
        for (int i = 0; i < backend.vulns()->count(); ++i)
            if (backend.vulns()->get(i).value("group").toBool())
                at = i;
        QVERIFY(at >= 0);
        const QVariantMap group = backend.vulns()->get(at);
        QCOMPARE(group.value("count").toInt(), 2);
        QCOMPARE(group.value("unread").toInt(), 2);
        QCOMPARE(group.value("unfixed").toInt(), 0);
        QCOMPARE(group.value("sev").toString(), QString("high"));

        const int before = backend.vulns()->count();
        backend.activate("vulns", at);
        QCOMPARE(backend.vulns()->count(), before + 2);
        QCOMPARE(backend.vulns()->get(at + 1).value("child").toBool(), true);
        QCOMPARE(backend.vulns()->get(at + 1).value("fixed").toString(), QString("5.13.4"));
        backend.activate("vulns", at + 2);
        QCOMPARE(desk.opened.size(), 1);
        QVERIFY(desk.opened.first().toString().startsWith("https://github.com/advisories/GHSA-"));
        QCOMPARE(backend.vulns()->get(at).value("unread").toInt(), 1);
    }

    void showsExploitedCvesNewestFirst() {
        Desk desk;
        Backend &backend = *desk.backend;
        const QVariantMap first = backend.kev()->get(0);
        QCOMPARE(first.value("cve").toString(), QString("CVE-2026-133146"));
        QCOMPARE(first.value("vendor").toString(), QString("Ping Identity"));
        QCOMPARE(first.value("due").toString(), QString("2026-12-20"));
        QCOMPARE(first.value("ransom").toBool(), false);
        QCOMPARE(backend.kev()->get(5).value("ransom").toBool(), true);
        // The flaw's name without the vendor and product it starts with,
        // and whole when it does not start with them.
        QCOMPARE(first.value("flaw").toString(), QString("Incomplete List of Disallowed Inputs Vulnerability"));
        QCOMPARE(backend.kev()->get(1).value("flaw").toString(),
                 QString("Barracuda Email Security Gateway OS Command Injection Vulnerability"));

        backend.activate("kev", 0);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl("https://nvd.nist.gov/vuln/detail/CVE-2026-133146")});
        QCOMPARE(backend.unreadKev(), 4);
    }

    void aSearchLooksThroughEverything() {
        Desk desk;
        Backend &backend = *desk.backend;
        QSignalSpy searched(&backend, &Backend::searchChanged);

        backend.setSearch("  zyxel ");
        QCOMPARE(backend.search(), QString("zyxel"));
        QCOMPARE(searched.size(), 1);
        // The 2021 entry the list leaves out is found.
        QCOMPARE(backend.kev()->count(), 1);
        QCOMPARE(backend.kev()->get(0).value("cve").toString(), QString("CVE-2020-29583"));
        QCOMPARE(backend.news()->count(), 0);
        QCOMPARE(backend.vulns()->count(), 0);
        QCOMPARE(backend.ctf()->count(), 0);

        // A headline off every chosen topic is found, and so is a medium advisory.
        backend.setSearch("video app");
        QCOMPARE(backend.news()->count(), 1);
        backend.setSearch("backdoorctf");
        QCOMPARE(backend.ctf()->count(), 1);

        backend.setSearch("");
        QCOMPARE(backend.kev()->count(), 7);
        backend.setSearch("");
        QCOMPARE(searched.size(), 4);
    }

    void showsTheCtfsThatAreNotOver() {
        Desk desk;
        Backend &backend = *desk.backend;
        QCOMPARE(backend.ctf()->count(), 4);
        // Soonest first.
        QCOMPARE(backend.ctf()->get(0).value("title").toString(),
                 QString("Root the Night: OffSec Dubai Chapter CTF 2026"));
        QCOMPARE(backend.ctf()->get(0).value("onsite").toBool(), true);
        QCOMPARE(backend.ctf()->get(3).value("weight").toDouble(), 77.38);
        QVERIFY(backend.ctf()->get(0).value("t").toLongLong() < backend.ctf()->get(1).value("t").toLongLong());

        // There is nothing to mark read on a CTF; opening one opens its page.
        backend.toggleRead("ctf", 0);
        backend.activate("ctf", 3);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl("https://ctftime.org/event/3472/")});

        // The first one runs from 14:00 to 16:00; by the evening it is over.
        desk.now = utc("2026-12-18T17:00:00Z");
        backend.refresh();
        QCOMPARE(backend.ctf()->count(), 3);
    }

    void opensEachPanesSource() {
        Desk desk(false);
        for (const QString &pane : {QString("news"), QString("vulns"), QString("kev"), QString("intel"), QString("ctf")})
            desk.backend->openSite(pane);
        desk.backend->openSite("nope");
        QCOMPARE(desk.opened.size(), 5);
        for (const QUrl &url : desk.opened)
            QCOMPARE(url.scheme(), QString("https"));
    }

    void neverOpensAnythingButAWebLink() {
        Desk desk(false);
        Item item;
        item.id = "kev:CVE-2026-99999";
        item.kind = "kev";
        item.title = "Planted";
        item.url = "file:///etc/passwd";
        item.time = desk.now - 100;
        desk.store.save({item});
        desk.reopen();
        QCOMPARE(desk.backend->kev()->count(), 1);
        desk.backend->activate("kev", 0);
        QCOMPARE(desk.opened.size(), 0);
        // It was still marked read: the row was acted on.
        QCOMPARE(desk.backend->unreadKev(), 0);
    }

    void keepsTheClockOnlyWhileActive() {
        Desk desk(false);
        Backend &backend = *desk.backend;
        QSignalSpy ticked(&backend, &Backend::nowChanged);
        QCOMPARE(backend.now(), desk.now);

        desk.now += 500;
        backend.setActive(true);
        QCOMPARE(backend.now(), desk.now);
        QCOMPARE(ticked.size(), 1);
        backend.setActive(true);
        QCOMPARE(ticked.size(), 1);
        backend.setActive(false);
        QCOMPARE(backend.active(), false);
    }
};

QTEST_MAIN(BackendTests)
#include "backend_tests.moc"
