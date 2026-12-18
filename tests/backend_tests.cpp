#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "watch.h"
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
        // A headline goes by its source and its link.
        const QString key = "thn " + link;
        const int at = rowOf(backend.news(), key);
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
        QCOMPARE(backend.news()->get(rowOf(backend.news(), key)).value("read").toBool(), true);
        desk.reopen();
        QCOMPARE(desk.backend->topics(), QStringList());
        QCOMPARE(desk.backend->news()->get(rowOf(desk.backend->news(), key)).value("read").toBool(), true);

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

    void marksEveryListReadAtOnce() {
        Desk desk;
        Backend &backend = *desk.backend;
        QVERIFY(backend.unreadNews() > 0 && backend.unreadVulns() > 0 && backend.unreadKev() > 0);
        // What a search hides is not what the user is looking at, and stays.
        backend.setSearch("barracuda");
        backend.markEverythingRead();
        backend.setSearch("");
        QCOMPARE(backend.unreadKev(), 4);
        backend.markEverythingRead();
        QCOMPARE(backend.unreadNews(), 0);
        QCOMPARE(backend.unreadVulns(), 0);
        QCOMPARE(backend.unreadKev(), 0);
        QCOMPARE(backend.fresh(), 0);
        // Kept, like any other reading.
        desk.reopen();
        QCOMPARE(desk.backend->unreadNews() + desk.backend->unreadVulns() + desk.backend->unreadKev(), 0);
    }

    void leavesOutWhatHasBeenRead() {
        Desk desk;
        Backend &backend = *desk.backend;
        const int all = backend.kev()->count();
        QCOMPARE(all, 7);
        QCOMPARE(backend.unreadKev(), 5);
        const int headlines = backend.news()->count();

        QSignalSpy changed(&backend, &Backend::filtersChanged);
        backend.toggleUnreadOnly();
        QVERIFY(backend.unreadOnly());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(backend.kev()->count(), 5);
        QCOMPARE(column(backend.kev(), "read").count("true"), 0);
        QCOMPARE(backend.news()->count(), backend.unreadNews());
        QCOMPARE(backend.vulns()->count(), backend.unreadVulns());

        // A row read while they are left out keeps its place, read, and can
        // be brought back; the next fetch asked for takes it away.
        const QString first = backend.kev()->get(0).value("key").toString();
        backend.toggleRead("kev", 0);
        QCOMPARE(backend.kev()->count(), 5);
        QCOMPARE(backend.kev()->get(0).value("key").toString(), first);
        QCOMPARE(backend.kev()->get(0).value("read").toBool(), true);
        QCOMPARE(backend.unreadKev(), 4);
        backend.openInBrowser("news", 0);
        QCOMPARE(backend.news()->get(0).value("read").toBool(), true);
        backend.refresh();
        QCOMPARE(backend.kev()->count(), 4);
        QVERIFY(backend.kev()->indexOf(first) < 0);
        QCOMPARE(backend.news()->count(), backend.unreadNews());

        // Marking a pane read is asking for it to empty.
        backend.markAllRead("kev");
        QCOMPARE(backend.kev()->count(), 0);
        // A search reaches what was read all the same.
        backend.setSearch("barracuda");
        QVERIFY(backend.kev()->count() > 0);
        backend.setSearch("");
        QCOMPARE(backend.kev()->count(), 0);

        // Kept between runs, and turned off again everything is back.
        desk.reopen();
        QVERIFY(desk.backend->unreadOnly());
        QCOMPARE(desk.backend->kev()->count(), 0);
        desk.backend->toggleUnreadOnly();
        QCOMPARE(desk.backend->kev()->count(), all);
        QCOMPARE(desk.backend->news()->count(), headlines);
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
        // Six ecosystems, and three vendors after them.
        QCOMPARE(backend.ecosystemList().size(), 9);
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

        // Return shows what is known about it and marks it read; O goes
        // straight to its record.
        backend.activate("kev", 0);
        QCOMPARE(desk.opened.size(), 0);
        QCOMPARE(backend.detail().value("cve").toString(), QString("CVE-2026-133146"));
        QCOMPARE(backend.unreadKev(), 4);
        backend.openInBrowser("kev", 1);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl("https://nvd.nist.gov/vuln/detail/CVE-2026-151754")});
        QCOMPARE(backend.unreadKev(), 3);
    }

    // A headline and an advisory about the catalog's first CVE, and a
    // headline about one whose number only starts the same.
    static void plantMentions(Desk &desk) {
        Item advisory;
        advisory.id = "GHSA-aaaa-bbbb-cccc";
        advisory.kind = "advisory";
        advisory.source = "npm";
        advisory.title = "Command injection in esg-client";
        advisory.url = "https://github.com/advisories/GHSA-aaaa-bbbb-cccc";
        advisory.time = desk.now - 3600;
        advisory.extra = {{"cve", "CVE-2026-151754"}, {"sev", "critical"}, {"pkg", "esg-client"}, {"fixed", "2.0.1"}};
        Item headline;
        headline.id = "news:1";
        headline.kind = "news";
        headline.source = "THN";
        headline.title = "Mail gateways attacked through cve-2026-151754";
        headline.url = "https://thn.example/gateways.html";
        headline.time = desk.now - 7200;
        Item other = headline;
        other.id = "news:2";
        other.title = "A fix for CVE-2026-1517540 is out";
        other.url = "https://thn.example/other.html";
        Item thread;
        thread.id = "oss:1";
        thread.kind = "oss";
        thread.source = "OSS-SEC";
        thread.title = "CVE-2026-151754: command injection in a mail gateway";
        thread.url = "https://seclists.org/oss-sec/2026/q4/1";
        thread.time = desk.now - 600;
        desk.store.save({advisory, headline, other, thread});
    }

    void aWatchedWordIsAWordOfItsOwn() {
        const QRegularExpression ssh = Watch::pattern({"ssh", "big-ip"});
        QVERIFY(ssh.match("A flaw in SSH servers").hasMatch());
        QVERIFY(ssh.match("F5 BIG-IP, again").hasMatch());
        QVERIFY(!ssh.match("OpenSSH 10.3 released").hasMatch());
        QVERIFY(!ssh.match("libssh2 and ssh_config").hasMatch());

        // One that starts or ends with a dot or a dash stands alone too.
        const QRegularExpression dotted = Watch::pattern({".net", "c-"});
        QVERIFY(dotted.match("A .NET flaw is exploited").hasMatch());
        QVERIFY(dotted.match(".net runtime update").hasMatch());
        QVERIFY(dotted.match("Patches for ASP.NET").hasMatch());
        QVERIFY(dotted.match("Objective C- at last").hasMatch());
        QVERIFY(!dotted.match("a .network of routers").hasMatch());

        QVERIFY(!Watch::pattern({}).match("anything").hasMatch());
    }

    void marksWhatIsOnTheWatchlist() {
        Desk desk;
        Backend &backend = *desk.backend;
        const auto watched = [](RowModel *model) {
            QStringList keys;
            for (const QVariantMap &row : model->rows())
                if (row.value("watched").toBool())
                    keys << row.value("key").toString();
            return keys;
        };
        QCOMPARE(backend.watched(), 0);
        QCOMPARE(watched(backend.kev()) + watched(backend.vulns()) + watched(backend.news()), QStringList());

        // A vendor, in whatever case it was typed, marks its exploited CVE.
        QSignalSpy status(&backend, &Backend::statusChanged);
        QVERIFY(backend.addWord("BARRACUDA"));
        QVERIFY(status.size() >= 1);
        QCOMPARE(watched(backend.kev()), QStringList{"kev:CVE-2026-151754"});
        QCOMPARE(backend.watched(), 1);
        // A package marks its advisories, and a project its mailing-list threads.
        QVERIFY(backend.addWord("vite"));
        QCOMPARE(watched(backend.vulns()), QStringList{"adv:npm:vite"});
        QVERIFY(backend.addWord("racktables"));
        const QStringList threads = watched(backend.news());
        QCOMPARE(threads.size(), 1);
        QVERIFY(backend.news()->get(rowOf(backend.news(), threads.first())).value("title").toString().contains("RackTables"));
        QCOMPARE(backend.watched(), 3);
        // A headline on the watchlist shows whatever the topics are.
        QVERIFY(backend.addWord("credential stealer"));
        QCOMPARE(watched(backend.news()).size(), 2);
        QCOMPARE(backend.watched(), 4);

        // Whole words only: "vit" is not Vite, and "racktable" not RackTables.
        QVERIFY(backend.addWord("vit"));
        QVERIFY(backend.addWord("racktable"));
        QCOMPARE(backend.watched(), 4);

        // The count is of what is still to read; the mark stays.
        backend.toggleRead("kev", rowOf(backend.kev(), "kev:CVE-2026-151754"));
        QCOMPARE(backend.watched(), 3);
        QCOMPARE(watched(backend.kev()), QStringList{"kev:CVE-2026-151754"});
        backend.markAllRead("vulns");
        backend.markAllRead("news");
        QCOMPARE(backend.watched(), 0);
        QCOMPARE(watched(backend.vulns()), QStringList{"adv:npm:vite"});

        // The list is kept, and taking a word off unmarks its rows.
        desk.reopen();
        QCOMPARE(watched(desk.backend->kev()), QStringList{"kev:CVE-2026-151754"});
        desk.backend->removeWord("barracuda");
        desk.backend->removeWord("vite");
        QCOMPARE(watched(desk.backend->kev()) + watched(desk.backend->vulns()), QStringList());
    }

    void marksTheThreadsOfAFoldedRow() {
        Desk desk;
        Backend &backend = *desk.backend;
        QVERIFY(backend.addWord("shacl"));
        // A project's threads are one row, marked for the one that names it.
        int group = -1;
        for (int i = 0; i < backend.news()->count() && group < 0; ++i) {
            const QVariantMap row = backend.news()->get(i);
            if (row.value("group").toBool() && row.value("watched").toBool())
                group = i;
        }
        QVERIFY(group >= 0);
        QCOMPARE(backend.watched(), 1);
        backend.activate("news", group);
        int marked = 0, children = 0;
        for (const QVariantMap &row : backend.news()->rows()) {
            if (!row.value("child").toBool())
                continue;
            ++children;
            marked += row.value("watched").toBool() ? 1 : 0;
        }
        QVERIFY(children > 1);
        QCOMPARE(marked, 1);
    }

    void keepsWhetherToNotify() {
        Desk desk;
        QVERIFY(desk.backend->notify());
        QSignalSpy filters(desk.backend.get(), &Backend::filtersChanged);
        desk.backend->toggleNotify();
        QCOMPARE(filters.size(), 1);
        QVERIFY(!desk.backend->notify());
        desk.reopen();
        QVERIFY(!desk.backend->notify());
        desk.backend->toggleNotify();
        QVERIFY(desk.backend->notify());
    }

    void tellsOnlyWhileNobodyIsLooking() {
        Desk desk;
        FakeNotices notices;
        desk.backend->setNotices(&notices);
        const QString catalog = "www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json";

        // In front of the user, a new exploited CVE is in the list they see.
        desk.backend->setActive(true);
        desk.now += 3601;
        desk.network.answer(catalog, kevWith({"CVE-2026-160001"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"2\"");
        desk.backend->refresh();
        QCOMPARE(desk.backend->kev()->get(0).value("cve").toString(), QString("CVE-2026-160001"));
        QCOMPARE(notices.shown.size(), 0);

        // Behind other windows, it is told.
        desk.backend->setActive(false);
        desk.now += 3601;
        desk.network.answer(catalog, kevWith({"CVE-2026-160001", "CVE-2026-160002"}, "Fortinet", "FortiOS", "2026-12-18"), 200, "\"3\"");
        desk.backend->refresh();
        QCOMPARE(notices.shown.size(), 1);
        QCOMPARE(notices.shown.first().lines, QStringList{"CVE-2026-160002 · Fortinet FortiOS"});
    }

    void showsWhatSomethingElseSaved() {
        Desk desk;
        const int before = desk.backend->kev()->count();
        // A background fetch is another process with the same file open.
        Store other(desk.dir.filePath("secops.db"));
        Item item;
        item.id = "kev:CVE-2026-170000";
        item.kind = "kev";
        item.title = "Saved elsewhere";
        item.time = desk.now - 60;
        item.extra = {{"cve", "CVE-2026-170000"}};
        other.save({item});
        QCOMPARE(desk.backend->kev()->count(), before);
        desk.backend->reload();
        QCOMPARE(desk.backend->kev()->count(), before + 1);
        QCOMPARE(desk.backend->kev()->get(0).value("cve").toString(), QString("CVE-2026-170000"));
    }

    void showsWhatIsKnownAboutACve() {
        Desk desk;
        plantMentions(desk);
        desk.network.answer("api.first.org/data/v1/epss?cve=CVE-2026-151754", fixture("epss.json"));
        Backend &backend = *desk.backend;
        QSignalSpy changed(&backend, &Backend::detailChanged);
        QVERIFY(backend.detail().isEmpty());

        const int row = rowOf(backend.kev(), "kev:CVE-2026-151754");
        QVERIFY(!backend.kev()->get(row).value("read").toBool());
        backend.activate("kev", row);
        QVERIFY(changed.size() >= 1);
        QVERIFY(backend.kev()->get(row).value("read").toBool());

        const QVariantMap detail = backend.detail();
        QCOMPARE(detail.value("cve").toString(), QString("CVE-2026-151754"));
        const QVariantMap kev = detail.value("kev").toMap();
        QCOMPARE(kev.value("vendor").toString(), QString("Barracuda Networks"));
        QVERIFY(kev.value("about").toString().contains("OS command injection"));
        QVERIFY(kev.value("action").toString().startsWith("Apply mitigations"));
        QCOMPARE(kev.value("added").toString(), QString("2026-12-17"));
        QCOMPARE(kev.value("due").toString(), QString("2026-12-20"));

        // FIRST was asked once, for this CVE alone, and its answer is shown.
        QCOMPARE(desk.network.asked("api.first.org/"), 1);
        QCOMPARE(desk.network.asked("api.first.org/data/v1/epss?cve=CVE-2026-151754"), 1);
        const QVariantMap epss = detail.value("epss").toMap();
        QCOMPARE(epss.value("state").toString(), QString("known"));
        QCOMPARE(epss.value("score").toDouble(), 0.94231);
        QCOMPARE(epss.value("percentile").toDouble(), 0.99876);
        QCOMPARE(epss.value("date").toString(), QString("2026-12-17"));

        // Its record, its advisory, then where it was named, newest first;
        // the CVE whose number is longer is another one.
        const QVariantList links = detail.value("links").toList();
        QStringList urls, kinds;
        for (const QVariant &link : links) {
            urls << link.toMap().value("url").toString();
            kinds << link.toMap().value("kind").toString();
        }
        QCOMPARE(kinds, (QStringList{"nvd", "advisory", "oss", "news"}));
        QCOMPARE(urls, (QStringList{"https://nvd.nist.gov/vuln/detail/CVE-2026-151754",
                                    "https://github.com/advisories/GHSA-aaaa-bbbb-cccc",
                                    "https://seclists.org/oss-sec/2026/q4/1", "https://thn.example/gateways.html"}));
        QCOMPARE(links.at(1).toMap().value("pkg").toString(), QString("esg-client"));
        QCOMPARE(links.at(1).toMap().value("rank").toInt(), 4);

        backend.openDetailLink(1);
        backend.openDetailLink(7);
        backend.openDetailLink(-1);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl("https://github.com/advisories/GHSA-aaaa-bbbb-cccc")});

        backend.closeDetail();
        QVERIFY(backend.detail().isEmpty());
        const int closed = changed.size();
        backend.closeDetail();
        QCOMPARE(changed.size(), closed);
    }

    void asksForAScoreOnceADay() {
        Desk desk;
        desk.network.answer("api.first.org/data/v1/epss", fixture("epss.json"));
        Backend &backend = *desk.backend;
        const int row = rowOf(backend.kev(), "kev:CVE-2026-151754");
        backend.showDetail("kev", row);
        backend.closeDetail();
        backend.showDetail("kev", row);
        QCOMPARE(desk.network.asked("api.first.org/"), 1);
        QCOMPARE(backend.detail().value("epss").toMap().value("state").toString(), QString("known"));

        // The app closed and opened the next day: the kept score shows, and a
        // new one is asked for. No answer leaves the kept one in place.
        desk.now += 86400 + 60;
        desk.network.answer("api.first.org/data/v1/epss", "busy", 503);
        desk.reopen();
        desk.backend->refresh();
        desk.backend->showDetail("kev", rowOf(desk.backend->kev(), "kev:CVE-2026-151754"));
        QCOMPARE(desk.network.asked("api.first.org/"), 2);
        const QVariantMap epss = desk.backend->detail().value("epss").toMap();
        QCOMPARE(epss.value("state").toString(), QString("known"));
        QCOMPARE(epss.value("score").toDouble(), 0.94231);
    }

    void saysWhenThereIsNoScore() {
        Desk desk;
        Backend &backend = *desk.backend;
        const int row = rowOf(backend.kev(), "kev:CVE-2026-151754");
        const auto state = [&] { return backend.detail().value("epss").toMap().value("state").toString(); };

        // Nobody answers.
        backend.showDetail("kev", row);
        QCOMPARE(state(), QString("failed"));
        // An error page that claims to be fine.
        desk.network.answer("api.first.org/data/v1/epss", "<html>Maintenance</html>");
        backend.showDetail("kev", row);
        QCOMPARE(state(), QString("failed"));
        // FIRST has not scored it, which is remembered for the day.
        desk.network.answer("api.first.org/data/v1/epss", "{\"status\":\"OK\",\"total\":0,\"data\":[]}");
        backend.showDetail("kev", row);
        QCOMPARE(state(), QString("unknown"));
        backend.showDetail("kev", row);
        QCOMPARE(state(), QString("unknown"));
        QCOMPARE(desk.network.asked("api.first.org/"), 3);
    }

    void forgetsAScoreNobodyHasOpenedInAWeek() {
        Desk desk;
        desk.network.answer("api.first.org/data/v1/epss", fixture("epss.json"));
        desk.backend->showDetail("kev", rowOf(desk.backend->kev(), "kev:CVE-2026-151754"));
        QCOMPARE(desk.store.keys("epss:"), QStringList{"epss:CVE-2026-151754"});

        // Started again within the week, it is still there to show.
        desk.now += 6 * 86400;
        desk.reopen();
        desk.backend->start();
        QCOMPARE(desk.store.keys("epss:"), QStringList{"epss:CVE-2026-151754"});

        desk.now += 2 * 86400;
        desk.reopen();
        desk.backend->start();
        QCOMPARE(desk.store.keys("epss:"), QStringList());
    }

    void leavesFirstAloneWhenToldToSlowDown() {
        Desk desk;
        Backend &backend = *desk.backend;
        const auto state = [&] { return backend.detail().value("epss").toMap().value("state").toString(); };
        desk.network.answer("api.first.org/data/v1/epss", "slow down", 429);
        backend.showDetail("kev", rowOf(backend.kev(), "kev:CVE-2026-151754"));
        QCOMPARE(state(), QString("waiting"));
        QCOMPARE(desk.network.asked("api.first.org/"), 1);

        // Neither that CVE nor another is asked for until an hour has passed.
        desk.network.answer("api.first.org/data/v1/epss", fixture("epss.json"));
        backend.showDetail("kev", rowOf(backend.kev(), "kev:CVE-2026-151754"));
        backend.showDetail("kev", rowOf(backend.kev(), "kev:CVE-2026-133146"));
        QCOMPARE(state(), QString("waiting"));
        QCOMPARE(desk.network.asked("api.first.org/"), 1);

        desk.now += 3601;
        backend.showDetail("kev", rowOf(backend.kev(), "kev:CVE-2026-151754"));
        QCOMPARE(state(), QString("known"));
        QCOMPARE(desk.network.asked("api.first.org/"), 2);
    }

    void asksOnceForAScoreStillOnItsWay() {
        // FIRST takes its time: the answer is held until the test lets it go.
        class SlowFirst : public FakeTransport {
        public:
            QList<std::function<void()>> held;
            void get(const Request &request, Done done) override {
                if (request.url.host() != "api.first.org")
                    return FakeTransport::get(request, done);
                FakeTransport::get(request, [this, done](const Response &response) { held << [done, response] { done(response); }; });
            }
        };
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        SlowFirst network;
        network.serveFixtures();
        network.answer("api.first.org/data/v1/epss", fixture("epss.json"));
        qint64 now = fixtureMorning();
        Backend backend(&store, &network, [&] { return now; });
        backend.refresh();
        const int row = rowOf(backend.kev(), "kev:CVE-2026-151754");

        backend.showDetail("kev", row);
        backend.closeDetail();
        backend.showDetail("kev", row);
        QCOMPARE(network.asked("api.first.org/"), 1);
        QCOMPARE(backend.detail().value("epss").toMap().value("state").toString(), QString("asking"));

        QCOMPARE(network.held.size(), 1);
        network.held.takeFirst()();
        QCOMPARE(backend.detail().value("epss").toMap().value("state").toString(), QString("known"));
    }

    void asksNothingWhileOffline() {
        // Filled, closed, and opened again without fetching, as --offline does.
        Desk desk;
        desk.reopen();
        const int before = desk.network.requests.size();
        QVERIFY(desk.backend->showDetail("kev", rowOf(desk.backend->kev(), "kev:CVE-2026-151754")));
        QCOMPARE(desk.network.requests.size(), before);
        QCOMPARE(desk.backend->detail().value("epss").toMap().value("state").toString(), QString("none"));
        QVERIFY(!desk.backend->detail().value("kev").toMap().isEmpty());
    }

    void findsTheCveARowNames() {
        Desk desk;
        plantMentions(desk);
        desk.backend->toggleTopic("linux");
        desk.backend->toggleTopic("network");
        desk.backend->toggleTopic("web");
        desk.reopen();
        desk.backend->refresh();
        Backend &backend = *desk.backend;

        // An advisory by its CVE; one without a CVE has no details.
        const int vite = rowOf(backend.vulns(), "adv:npm:vite");
        QVERIFY(backend.showDetail("vulns", vite));
        QCOMPARE(backend.detail().value("cve").toString(), QString("CVE-2026-140097"));
        // It is in no catalog, and its own advisory is listed.
        QVERIFY(!backend.detail().contains("kev"));
        QCOMPARE(backend.detail().value("links").toList().size(), 2);
        backend.closeDetail();

        // A headline by the CVE in its title, in capitals whatever it wrote.
        const int headline = rowOf(backend.news(), "news:1");
        QVERIFY(backend.showDetail("news", headline));
        QCOMPARE(backend.detail().value("cve").toString(), QString("CVE-2026-151754"));
        QVERIFY(backend.news()->get(rowOf(backend.news(), "news:1")).value("read").toBool());
        backend.closeDetail();

        // A row that names none opens nothing and stays unread.
        int plain = -1;
        for (int i = 0; i < backend.news()->count() && plain < 0; ++i) {
            const QVariantMap row = backend.news()->get(i);
            if (!row.value("group").toBool() && !row.value("title").toString().contains("CVE-", Qt::CaseInsensitive))
                plain = i;
        }
        QVERIFY(plain >= 0);
        const bool read = backend.news()->get(plain).value("read").toBool();
        QVERIFY(!backend.showDetail("news", plain));
        QVERIFY(backend.detail().isEmpty());
        QCOMPARE(backend.news()->get(plain).value("read").toBool(), read);
        QVERIFY(!backend.showDetail("ctf", 0));
        QVERIFY(!backend.showDetail("kev", 999));
        QVERIFY(!backend.showDetail("nowhere", 0));
    }

    void copiesARowsLinkOrItsCve() {
        Desk desk;
        Backend &backend = *desk.backend;
        QStringList copied;
        backend.setCopier([&](const QString &text) { copied << text; });

        const int barracuda = rowOf(backend.kev(), "kev:CVE-2026-151754");
        QCOMPARE(backend.cveAt("kev", barracuda), QString("CVE-2026-151754"));
        QCOMPARE(backend.copyCve("kev", barracuda), QString("CVE-2026-151754"));
        QCOMPARE(backend.copyLink("kev", barracuda), QString("https://nvd.nist.gov/vuln/detail/CVE-2026-151754"));
        QCOMPARE(copied, (QStringList{"CVE-2026-151754", "https://nvd.nist.gov/vuln/detail/CVE-2026-151754"}));
        // Copying is not reading.
        QCOMPARE(backend.kev()->get(barracuda).value("read").toBool(), false);

        // A row that names no CVE copies none, and says so by returning nothing.
        QCOMPARE(backend.cveAt("ctf", 0), QString());
        QCOMPARE(backend.copyCve("ctf", 0), QString());
        QCOMPARE(backend.copyLink("ctf", 0), QString("https://ctftime.org/event/3523/"));
        QCOMPARE(backend.copyLink("ctf", 99), QString());
        QCOMPARE(backend.copyLink("nowhere", 0), QString());
        QCOMPARE(copied.size(), 3);

        // The CVE whose details are open.
        QCOMPARE(backend.copyDetailCve(), QString());
        QVERIFY(backend.showDetail("kev", barracuda));
        QCOMPARE(backend.copyDetailCve(), QString("CVE-2026-151754"));
        QCOMPARE(copied.size(), 4);
    }

    void showsAVendorsOwnAdvisories() {
        Desk desk;
        Backend &backend = *desk.backend;
        const int before = backend.vulns()->count();
        QCOMPARE(backend.ecosystemList().size(), 9);
        // None is asked until it is turned on.
        QCOMPARE(desk.network.asked("sec.cloudapps.cisco.com"), 0);
        backend.toggleEcosystem("cisco");
        backend.toggleEcosystem("paloalto");
        QVERIFY(backend.ecosystems().contains("cisco"));
        desk.now += 120;
        backend.refresh();
        QCOMPARE(desk.network.asked("sec.cloudapps.cisco.com"), 1);

        // High and critical show, a row each, newest first among their own;
        // the informational ones wait for "medium+low".
        QCOMPARE(backend.vulns()->count(), before + 4);
        const int row = rowOf(backend.vulns(), "adv:cisco:vendor:cisco https://sec.cloudapps.cisco.com/security/center/content/CiscoSecurityAdvisory/cisco-sa-madeup-dos-a1B2c3D4");
        const QVariantMap cisco = backend.vulns()->get(row);
        QCOMPARE(cisco.value("eco").toString(), QString("CISCO"));
        QCOMPARE(cisco.value("pkg").toString(), QString("cisco-sa-madeup-dos-a1B2c3D4"));
        QCOMPARE(cisco.value("sev").toString(), QString("high"));
        QCOMPARE(cisco.value("group").toBool(), false);
        // Its CVEs, and whose advisory it is, in words.
        QCOMPARE(cisco.value("id").toString(), QString("CVE-2026-190001 +2"));
        QCOMPARE(cisco.value("by").toString(), QString("Cisco Systems, Inc."));
        const QVariantMap paloAlto = backend.vulns()->get(rowOf(backend.vulns(), "adv:paloalto:vendor:paloalto https://security.paloaltonetworks.com/CVE-2026-190030"));
        QCOMPARE(paloAlto.value("eco").toString(), QString("PALO ALTO"));
        QCOMPARE(paloAlto.value("pkg").toString(), QString("CVE-2026-190030"));
        // Named once, not twice.
        QCOMPARE(paloAlto.value("id").toString(), QString());
        backend.toggleAllSeverities();
        QVERIFY(backend.vulns()->indexOf("adv:cisco:vendor:cisco https://sec.cloudapps.cisco.com/security/center/content/CiscoSecurityAdvisory/cisco-sa-madeup-hardening-Qq1") >= 0);
        QVERIFY(backend.vulns()->indexOf("adv:paloalto:vendor:paloalto https://security.paloaltonetworks.com/PAN-SA-2026-0901") >= 0);
        backend.toggleAllSeverities();

        // It opens on the vendor's own site, and its details are found by
        // any of the CVEs it is about.
        backend.activate("vulns", row);
        QCOMPARE(desk.opened.last(), QUrl("https://sec.cloudapps.cisco.com/security/center/content/CiscoSecurityAdvisory/cisco-sa-madeup-dos-a1B2c3D4"));
        QCOMPARE(backend.cveAt("vulns", row), QString("CVE-2026-190001"));
        desk.store.save({Item{"kev:CVE-2026-190002", "kev", "KEV", "Made-Up Appliance Flaw", "https://nvd.nist.gov/vuln/detail/CVE-2026-190002",
                              desk.now, QJsonObject{{"cve", "CVE-2026-190002"}}, false}});
        backend.reload();
        QVERIFY(backend.showDetail("kev", rowOf(backend.kev(), "kev:CVE-2026-190002")));
        QStringList linked;
        for (const QVariant &link : backend.detail().value("links").toList())
            linked << link.toMap().value("pkg").toString();
        QVERIFY(linked.contains("cisco-sa-madeup-dos-a1B2c3D4"));
        backend.closeDetail();

        // A watchlist word for the vendor marks its advisories, whatever their titles.
        QVERIFY(backend.addWord("cisco"));
        QCOMPARE(backend.vulns()->get(rowOf(backend.vulns(), "adv:cisco:vendor:cisco https://sec.cloudapps.cisco.com/security/center/content/CiscoSecurityAdvisory/cisco-sa-madeup-bypass-Zz9Yy8")).value("watched").toBool(), true);
        QCOMPARE(paloAlto.value("watched").toBool(), false);

        // Turned off, its rows go, and the choice is kept.
        backend.toggleEcosystem("cisco");
        QCOMPARE(column(backend.vulns(), "eco").count("CISCO"), 0);
        desk.reopen();
        QCOMPARE(column(desk.backend->vulns(), "eco").count("CISCO"), 0);
        QCOMPARE(column(desk.backend->vulns(), "eco").count("PALO ALTO"), 2);
    }

    void showsTheUsersOwnFeedsWhole() {
        Desk desk;
        Backend &backend = *desk.backend;
        desk.network.answer("blog.vendor.example/feed.atom", fixture("atom.xml"));
        const int before = backend.news()->count();
        QCOMPARE(backend.sites().size(), 6);
        QCOMPARE(backend.feeds().size(), 0);

        // Only an address on the web is taken, once, and none with a password.
        QVERIFY(!backend.addFeed("blog.vendor.example/feed.atom").isEmpty());
        QVERIFY(!backend.addFeed("file:///etc/passwd").isEmpty());
        QVERIFY(!backend.addFeed("javascript:alert(1)").isEmpty());
        QVERIFY(!backend.addFeed("https://").isEmpty());
        QVERIFY(!backend.addFeed("https://user:secret@blog.vendor.example/feed.atom").isEmpty());
        QCOMPARE(desk.store.list("feeds"), QStringList());
        QSignalSpy changed(&backend, &Backend::filtersChanged);
        QCOMPARE(backend.addFeed("  https://blog.vendor.example/feed.atom "), QString());
        QCOMPARE(changed.count(), 1);
        QVERIFY(!backend.addFeed("https://blog.vendor.example/feed.atom").isEmpty());
        QCOMPARE(desk.store.list("feeds"), QStringList{"https://blog.vendor.example/feed.atom"});
        QCOMPARE(backend.feeds().size(), 1);
        QCOMPARE(backend.feeds().first().toMap().value("code").toString(), QString("VENDOR"));

        // It is fetched with the next fetch, and both its headlines show
        // though neither is on a topic: the user asked for this feed.
        backend.refresh();
        QCOMPARE(desk.network.asked("blog.vendor.example/feed.atom"), 1);
        QCOMPARE(backend.news()->count(), before + 2);
        QVERIFY(column(backend.news(), "src").contains("VENDOR"));
        QVERIFY(column(backend.news(), "title").contains("Quarterly Notes From an Imaginary Response Team"));

        // A site turned off leaves the list, and comes back as it was.
        const int thn = column(backend.news(), "src").count("THN");
        QVERIFY(thn > 0);
        backend.toggleSource("thn");
        QCOMPARE(column(backend.news(), "src").count("THN"), 0);
        QCOMPARE(backend.sitesOff(), QStringList{"thn"});
        backend.toggleSource("oss");
        QCOMPARE(column(backend.news(), "kind").count("oss"), 0);
        backend.toggleSource("nothing");
        QCOMPARE(desk.store.list("sourcesOff"), (QStringList{"thn", "oss"}));

        // All of it is kept, and a feed taken away takes its headlines along.
        desk.reopen();
        QCOMPARE(column(desk.backend->news(), "src").count("THN"), 0);
        QCOMPARE(column(desk.backend->news(), "src").count("VENDOR"), 2);
        desk.backend->toggleSource("thn");
        desk.backend->toggleSource("oss");
        QCOMPARE(column(desk.backend->news(), "src").count("THN"), thn);
        const QString feed = Fetcher::custom("https://blog.vendor.example/feed.atom").id;
        QVERIFY(!desk.store.value("asked:" + feed).isEmpty());
        desk.backend->removeFeed("https://blog.vendor.example/feed.atom");
        QCOMPARE(desk.backend->news()->count(), before);
        QCOMPARE(desk.backend->feeds().size(), 0);
        // Nothing of it is kept: not its headlines, nor when it was asked.
        for (const Item &item : desk.store.items("news"))
            QVERIFY(item.source != "VENDOR");
        for (const char *about : {"asked:", "filled:", "blocked:"})
            QCOMPARE(desk.store.value(about + feed), QString());
        QCOMPARE(desk.store.keys("etag:").filter(feed) + desk.store.keys("modified:").filter(feed), QStringList());

        // Twenty is the most.
        for (int i = 0; i < 20; ++i)
            QCOMPARE(desk.backend->addFeed(QString("https://feed%1.example/rss").arg(i)), QString());
        QVERIFY(!desk.backend->addFeed("https://one-too-many.example/rss").isEmpty());
    }

    void saysWhenANewerVersionIsOut() {
        QCoreApplication::setApplicationVersion("0.1.0");
        Desk desk;
        QCOMPARE(desk.backend->newer(), QString());

        QSignalSpy changed(desk.backend.get(), &Backend::releaseChanged);
        desk.network.answer("api.github.com/repos/umibear/secops/releases/latest", fixture("release.json"));
        desk.now += 24 * 3600;
        desk.backend->refresh();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(desk.backend->newer(), QString("0.2.0"));
        desk.backend->openRelease();
        QCOMPARE(desk.opened.last(), QUrl("https://github.com/umibear/secops/releases/latest"));

        // Once this is that version, or a later one, there is nothing to say.
        QCoreApplication::setApplicationVersion("0.2.0");
        QCOMPARE(desk.backend->newer(), QString());
        QCoreApplication::setApplicationVersion("0.10.0");
        QCOMPARE(desk.backend->newer(), QString());
        QCoreApplication::setApplicationVersion("0.1.9");
        desk.reopen();
        QCOMPARE(desk.backend->newer(), QString("0.2.0"));
        QCoreApplication::setApplicationVersion({});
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
        desk.backend->openInBrowser("kev", 0);
        QCOMPARE(desk.opened.size(), 0);
        // It was still marked read: the row was acted on.
        QCOMPARE(desk.backend->unreadKev(), 0);

        // A CVE's details build its links from the checked id, so a planted
        // link is not among them either.
        Item named = item;
        named.id = "kev:CVE-2026-88888";
        named.extra = {{"cve", "CVE-2026-88888"}};
        desk.store.save({named});
        desk.reopen();
        desk.backend->activate("kev", rowOf(desk.backend->kev(), "kev:CVE-2026-88888"));
        QCOMPARE(desk.backend->detail().value("links").toList().size(), 1);
        desk.backend->openDetailLink(0);
        QCOMPARE(desk.opened, QList<QUrl>{QUrl("https://nvd.nist.gov/vuln/detail/CVE-2026-88888")});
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
