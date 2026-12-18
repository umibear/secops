#include <QDateTime>
#include <QFile>
#include <QJsonObject>
#include <QtTest>

#include "parse.h"

namespace {

QByteArray fixture(const QString &name) {
    QFile file(QFINDTESTDATA("tests/fixtures/" + name));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

qint64 utc(const QString &iso) {
    return QDateTime::fromString(iso, Qt::ISODate).toSecsSinceEpoch();
}

// JSON written with single quotes, so the tests need no raw strings: moc
// loses its place in a file that has one with a quote inside.
QByteArray json(QByteArray text) {
    return text.replace('\'', '"');
}

const QByteArray errorPage = "<!DOCTYPE html><html><head><title>503</title></head>"
                             "<body><h1>Service Unavailable</h1></body></html>";

} // namespace

class ParseTests : public QObject {
    Q_OBJECT

private slots:
    void decodesEntities() {
        QCOMPARE(Parse::decodeEntities("Breach &amp; Recall"), QString("Breach & Recall"));
        QCOMPARE(Parse::decodeEntities("A region&#8217;s &#x201C;grid&#x201d;"), QString("A region’s “grid”"));
        QCOMPARE(Parse::decodeEntities("a &lt;b&gt; &quot;c&quot; &apos;d&apos;&nbsp;e"), QString("a <b> \"c\" 'd' e"));
        // Decoded once: what was escaped twice stays escaped once.
        QCOMPARE(Parse::decodeEntities("&amp;lt;script&amp;gt;"), QString("&lt;script&gt;"));
        // An unknown name is left as written; a number that is no character is a space.
        QCOMPARE(Parse::decodeEntities("&bogus; R&D &#0; &#27; &#xD800; &#9999999;"), QString("&bogus; R&D        "));
        QCOMPARE(Parse::decodeEntities("no entities"), QString("no entities"));
    }

    void takesOnlyWebLinks() {
        QVERIFY(Parse::isWebUrl("https://example.com/a?b=c"));
        QVERIFY(Parse::isWebUrl("http://example.com"));
        QVERIFY(!Parse::isWebUrl("javascript:alert(1)"));
        QVERIFY(!Parse::isWebUrl("file:///etc/passwd"));
        QVERIFY(!Parse::isWebUrl("https://"));
        QVERIFY(!Parse::isWebUrl("/relative/path"));
        QVERIFY(!Parse::isWebUrl(""));
    }

    void readsEveryNewsFeed_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("link");
        QTest::addColumn<QString>("time");

        QTest::newRow("thn") << "thn.xml"
                             << "Fake Recruiter Messages Deliver a New Credential Stealer"
                             << "https://thn.example/2026/12/fixture-1.html"
                             << "2026-12-18T06:04:58Z"; // written as 11:34:58 +0530
        QTest::newRow("krebs") << "krebs.xml" << "Automated Attack Tools Shorten the Window Between Patch and Exploit"
                               << "https://krebs.example/2026/12/fixture-1/"
                               << "2026-12-16T03:00:29Z";
        // A title and a link in CDATA, an entity inside the CDATA, and UTC written as GMT.
        QTest::newRow("darkreading")
            << "dr.xml" << "Medical Device Maker Reports a 14M+ Record Breach & a Recall"
            << "https://dr.example/news/fixture-1"
            << "2026-12-17T22:35:32Z";
        QTest::newRow("record")
            << "rec.xml" << "Spyware vendor built a zero-click exploit for a messaging app, researchers say"
            << "https://rec.example/fixture-1"
            << "2026-12-17T19:33:00Z";
        QTest::newRow("securityaffairs")
            << "sa.xml"
            << "Flaws in a mail gateway, a CMS plugin and an identity server added to the exploited catalog"
            << "https://sa.example/2026/12/fixture-1/"
            << "2026-12-17T23:40:52Z";
    }

    void readsEveryNewsFeed() {
        QFETCH(QString, file);
        QFETCH(QString, title);
        QFETCH(QString, link);
        QFETCH(QString, time);

        const auto items = Parse::feed(fixture(file), "SRC");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 4);
        const Item &first = items->first();
        QCOMPARE(first.title, title);
        QCOMPARE(first.url, link);
        QCOMPARE(first.id, link);
        QCOMPARE(first.time, utc(time));
        QCOMPARE(first.kind, QString("news"));
        QCOMPARE(first.source, QString("SRC"));
    }

    void decodesAFeedTitle() {
        const auto items = Parse::feed(fixture("sa.xml"), "SECAFF");
        QVERIFY(items.has_value());
        QCOMPARE(items->at(2).title,
                 QString("A Region’s Energy Sector Faces Another Cyberattack, One Year On"));
    }

    void aFeedOnABadDay() {
        const QByteArray whole = fixture("thn.xml");
        QVERIFY(!whole.isEmpty());
        QVERIFY(!Parse::feed({}, "THN").has_value());
        QVERIFY(!Parse::feed(errorPage, "THN").has_value());
        QVERIFY(!Parse::feed("{\"message\": \"rate limited\"}", "THN").has_value());

        // Cut off inside the third item: the two that arrived whole are kept.
        const qsizetype third = whole.indexOf("<item>", whole.indexOf("<item>", whole.indexOf("<item>") + 1) + 1);
        const auto partial = Parse::feed(whole.left(third + 40), "THN");
        QVERIFY(partial.has_value());
        QCOMPARE(partial->size(), 2);

        // A feed with nothing in it is a feed.
        const auto empty = Parse::feed("<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>x</title></channel></rss>", "THN");
        QVERIFY(empty.has_value());
        QVERIFY(empty->isEmpty());
    }

    void aFeedItemThatIsNotAHeadlineIsLeftOut() {
        const QByteArray xml =
            "<?xml version='1.0'?><rss version='2.0'><channel>"
            "<item><title>Script link</title><link>javascript:alert(1)</link>"
            "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item>"
            "<item><title>No date</title><link>https://example.com/a</link></item>"
            "<item><title>Bad date</title><link>https://example.com/b</link><pubDate>yesterday</pubDate></item>"
            "<item><title> </title><link>https://example.com/c</link>"
            "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item>"
            "<item><title>Kept &lt;b&gt;as text&lt;/b&gt;\n     on one line</title>"
            "<link> https://example.com/d </link><pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate>"
            "<media:title xmlns:media='http://search.yahoo.com/mrss/'>Not the title</media:title></item>"
            "</channel></rss>";
        const auto items = Parse::feed(xml, "X");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 1);
        QCOMPARE(items->first().title, QString("Kept <b>as text</b> on one line"));
        QCOMPARE(items->first().url, QString("https://example.com/d"));

        // A title of any length is cut to a headline's.
        const QByteArray longTitle = "<rss><channel><item><title>" + QByteArray(5000, 'A')
                                     + "</title><link>https://example.com/e</link>"
                                       "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item></channel></rss>";
        QCOMPARE(Parse::feed(longTitle, "X")->first().title.size(), 300);
    }

    void aTitleReadsAsItWasWritten() {
        // U+202E turns the text after it around and U+2066 sets it apart,
        // so that a title reads as another than the one written.
        const QByteArray xml = "<rss><channel><item>"
            "<title>Patch &#x202E;won&#x202C; for&#x2066; CVE-2026-1&#x2069; today</title>"
            "<link>https://example.com/a</link><pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item></channel></rss>";
        const auto items = Parse::feed(xml, "X");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 1);
        QCOMPARE(items->first().title, QString("Patch won for CVE-2026-1 today"));

        // XML has no way to send a control character; JSON has, and each is a space.
        const auto events = Parse::ctfs(json("[{'id': 7, 'title': 'Made\\u001b[31mUp\\u0007 CTF\\u202e 2026', "
                                             "'start': '2026-12-20T10:00:00+00:00', 'finish': '2026-12-21T10:00:00+00:00'}]"));
        QVERIFY(events.has_value());
        QCOMPARE(events->size(), 1);
        QCOMPARE(events->first().title, QString("Made [31mUp CTF 2026"));
    }

    void aFeedThatSendsTooMuchIsCut() {
        const QByteArray date = "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate>";
        // A link of no real length is no link, whatever stands beside it.
        const QByteArray longLink = "<rss><channel>"
            "<item><title>Too long</title><link>https://example.com/" + QByteArray(3000, 'a') + "</link>" + date + "</item>"
            "<item><title>Kept</title><link>https://example.com/" + QByteArray(1000, 'a') + "</link>" + date + "</item>"
            "</channel></rss>";
        const auto linked = Parse::feed(longLink, "X");
        QVERIFY(linked.has_value());
        QCOMPARE(linked->size(), 1);
        QCOMPARE(linked->first().title, QString("Kept"));
        QVERIFY(!Parse::isWebUrl("https://example.com/" + QString(3000, 'a')));

        // More items than any feed lists: the first five hundred are kept.
        QByteArray many = "<rss><channel>";
        for (int i = 0; i < 2000; ++i)
            many += "<item><title>Item " + QByteArray::number(i) + "</title><link>https://example.com/" + QByteArray::number(i)
                    + "</link>" + date + "</item>";
        many += "</channel></rss>";
        const auto cut = Parse::feed(many, "X");
        QVERIFY(cut.has_value());
        QCOMPARE(cut->size(), 500);
        QCOMPARE(cut->first().title, QString("Item 0"));
        QCOMPARE(Parse::ossSecurity(many)->size(), 500);
    }

    void readsOssSecurity() {
        const auto items = Parse::ossSecurity(fixture("oss.xml"));
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 15);
        QCOMPARE(items->first().title, QString("Template-Toolkit versions before 3.107 for Perl (12 CVEs)"));
        QCOMPARE(items->first().url, QString("https://seclists.org/oss-sec/2026/q4/1242"));
        QCOMPARE(items->first().time, utc("2026-12-18T00:12:52Z"));
        QCOMPARE(items->first().kind, QString("oss"));
        QCOMPARE(items->first().extra.value("sev").toString(), QString());

        QCOMPARE(items->at(8).title,
                 QString("CVE-2026-150738: Apache Jena Fuseki: SHACL SERVICE check bypass in Fuseki 6.3.0"));
        QCOMPARE(items->at(8).extra.value("sev").toString(), QString("important"));
        QCOMPARE(items->at(9).extra.value("sev").toString(), QString("critical"));
        QCOMPARE(items->at(10).extra.value("sev").toString(), QString("moderate"));
        // The title's own entities are decoded.
        QVERIFY(items->at(11).title.startsWith("Re: CVE-2026-145930 \"Dirty Wrap\": Linux privilege escalation"));

        QVERIFY(!Parse::ossSecurity(errorPage).has_value());
        QVERIFY(!Parse::ossSecurity({}).has_value());
    }

    void readsAStatedCvssScore() {
        const QByteArray xml =
            "<rss><channel>"
            "<item><title>CVE-2026-1: thing: flaw</title><link>https://seclists.org/oss-sec/2026/q4/1</link>"
            "<description>&lt;p&gt;Posted&lt;/p&gt;CVSS v3.1 score: 9.8 (Critical)&lt;br&gt;Severity: low</description>"
            "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item>"
            "<item><title>CVE-2026-2: thing: flaw</title><link>https://seclists.org/oss-sec/2026/q4/2</link>"
            "<description>CVSS: 5.3&lt;br&gt;Severity: Moderate</description>"
            "<pubDate>Thu, 17 Dec 2026 10:00:00 GMT</pubDate></item>"
            "</channel></rss>";
        const auto items = Parse::ossSecurity(xml);
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 2);
        QCOMPARE(items->at(0).extra.value("score").toString(), QString("9.8"));
        QCOMPARE(items->at(0).extra.value("sev").toString(), QString("critical"));
        QCOMPARE(items->at(1).extra.value("score").toString(), QString("5.3"));
        QCOMPARE(items->at(1).extra.value("sev").toString(), QString("moderate"));
    }

    void readsAdvisories() {
        const auto items = Parse::advisories(fixture("advisories-npm.json"), "npm");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 5);
        const Item &first = items->first();
        QCOMPARE(first.id, QString("GHSA-p4f5-76q4-ffq7"));
        QCOMPARE(first.kind, QString("advisory"));
        QCOMPARE(first.source, QString("npm"));
        QCOMPARE(first.title, QString("Vite: Network-exposed development server permits remote code execution"));
        QCOMPARE(first.url, QString("https://github.com/advisories/GHSA-p4f5-76q4-ffq7"));
        QCOMPARE(first.time, utc("2026-12-16T17:26:37Z"));
        QCOMPARE(first.extra.value("cve").toString(), QString("CVE-2026-140097"));
        QCOMPARE(first.extra.value("sev").toString(), QString("critical"));
        QCOMPARE(first.extra.value("pkg").toString(), QString("vite"));
        QCOMPARE(first.extra.value("fixed").toString(), QString("8.3.7"));
    }

    void advisoriesOnABadDay() {
        QVERIFY(!Parse::advisories({}, "npm").has_value());
        QVERIFY(!Parse::advisories(errorPage, "npm").has_value());
        // GitHub's rate-limit answer is an object, not a list.
        QVERIFY(!Parse::advisories(json("{'message': 'API rate limit exceeded'}"), "npm").has_value());
        QVERIFY(!Parse::advisories(fixture("advisories-npm.json").left(900), "npm").has_value());

        // Ids that are not an advisory's, one of them for a line break after
        // it, then no fix and a severity GitHub does not use.
        const auto items = Parse::advisories(
            json("[{'ghsa_id': '../../evil', 'summary': 'x', 'published_at': '2026-12-16T17:26:37Z'},"
                 " {'ghsa_id': 'GHSA-aaaa-bbbb-dddd\\n', 'summary': 'x', 'published_at': '2026-12-16T17:26:37Z'},"
                 " {'ghsa_id': 'GHSA-aaaa-bbbb-cccc', 'summary': 'No fix yet', 'severity': 'URGENT',"
                 "  'published_at': '2026-12-16T17:26:37Z', 'html_url': 'javascript:alert(1)',"
                 "  'vulnerabilities': [{'package': {'name': 'left-pad'}, 'first_patched_version': null}]}]"),
            "npm");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 1);
        QCOMPARE(items->first().url, QString("https://github.com/advisories/GHSA-aaaa-bbbb-cccc"));
        QCOMPARE(items->first().extra.value("fixed").toString(), QString());
        QCOMPARE(items->first().extra.value("sev").toString(), QString());
        QCOMPARE(items->first().extra.value("pkg").toString(), QString("left-pad"));
    }

    void readsTheKevCatalog() {
        const auto items = Parse::kev(fixture("kev.json"));
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 8);
        const Item &first = items->first();
        QCOMPARE(first.id, QString("kev:CVE-2026-151754"));
        QCOMPARE(first.title, QString("Barracuda Email Security Gateway OS Command Injection Vulnerability"));
        QCOMPARE(first.url, QString("https://nvd.nist.gov/vuln/detail/CVE-2026-151754"));
        QCOMPARE(first.time, utc("2026-12-17T00:00:00Z"));
        QCOMPARE(first.extra.value("vendor").toString(), QString("Barracuda Networks"));
        QCOMPARE(first.extra.value("product").toString(), QString("Email Security Gateway (ESG)"));
        QCOMPARE(first.extra.value("due").toString(), QString("2026-12-20"));
        QCOMPARE(first.extra.value("ransom").toBool(), false);
        QCOMPARE(items->at(5).extra.value("ransom").toBool(), true);
    }

    void keepsWhatTheCatalogSaysAboutAFlaw() {
        const auto items = Parse::kev(fixture("kev.json"));
        QVERIFY(items.has_value());
        const QJsonObject extra = items->first().extra;
        QVERIFY(extra.value("about").toString().startsWith("Barracuda Email Security Gateway (ESG) contains an OS command"));
        QVERIFY(extra.value("action").toString().startsWith("Apply mitigations"));
        // A catalog entry is a paragraph, not a page.
        const QByteArray longOne = "{\"vulnerabilities\":[{\"cveID\":\"CVE-2026-1000\",\"dateAdded\":\"2026-12-01\","
                                   "\"vulnerabilityName\":\"x\",\"shortDescription\":\"" + QByteArray(5000, 'a') + "\"}]}";
        QCOMPARE(Parse::kev(longOne)->first().extra.value("about").toString().size(), 1200);
    }

    void readsAnEpssScore() {
        const auto score = Parse::epss(fixture("epss.json"), "CVE-2026-151754");
        QVERIFY(score.has_value());
        QCOMPARE(score->value("score").toDouble(), 0.94231);
        QCOMPARE(score->value("percentile").toDouble(), 0.99876);
        QCOMPARE(score->value("date").toString(), QString("2026-12-17"));
        // Numbers written as numbers are the same numbers.
        const auto plain = Parse::epss("{\"data\":[{\"cve\":\"cve-2026-1\",\"epss\":0.5,\"percentile\":1}]}", "CVE-2026-1");
        QVERIFY(plain.has_value());
        QCOMPARE(plain->value("score").toDouble(), 0.5);
        QCOMPARE(plain->value("date").toString(), QString());
    }

    void readsCiscosAdvisories() {
        const auto items = Parse::vendorAdvisories(fixture("cisco.xml"), "cisco");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 3);
        const Item &first = items->first();
        QCOMPARE(first.kind, QString("advisory"));
        QCOMPARE(first.source, QString("cisco"));
        QCOMPARE(first.title, QString("Made-Up Appliance Software Web Services Denial of Service Vulnerabilities"));
        // The advisory's own address, without the feed's tracking.
        QCOMPARE(first.url, QString("https://sec.cloudapps.cisco.com/security/center/content/CiscoSecurityAdvisory/cisco-sa-madeup-dos-a1B2c3D4"));
        QCOMPARE(first.id, first.url);
        QCOMPARE(first.time, utc("2026-12-17T19:43:20Z"));
        QCOMPARE(first.extra.value("sev").toString(), QString("high"));
        QCOMPARE(first.extra.value("cve").toString(), QString("CVE-2026-190001"));
        QCOMPARE(first.extra.value("cves").toString(), QString("CVE-2026-190001 CVE-2026-190002 CVE-2026-190003"));
        QCOMPARE(first.extra.value("name").toString(), QString("cisco-sa-madeup-dos-a1B2c3D4"));
        QCOMPARE(first.extra.value("vendor").toString(), QString("Cisco Systems, Inc."));
        // None of the advisory's text is kept.
        QVERIFY(!QJsonDocument(first.extra).toJson().contains("summary"));
        QCOMPARE(items->at(1).extra.value("sev").toString(), QString("critical"));
        QCOMPARE(items->at(2).extra.value("sev").toString(), QString("info"));
        QCOMPARE(items->at(2).extra.value("cve").toString(), QString());
    }

    void readsFortinetsAdvisories() {
        const auto items = Parse::vendorAdvisories(fixture("fortinet.xml"), "fortinet");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 3);
        QCOMPARE(items->at(0).title, QString("Made-up path confusion in a management console"));
        QCOMPARE(items->at(0).url, QString("https://fortiguard.fortinet.com/psirt/FG-IR-26-901"));
        QCOMPARE(items->at(0).extra.value("name").toString(), QString("FG-IR-26-901"));
        // It states a score; the word is from its own bands.
        QCOMPARE(items->at(0).extra.value("sev").toString(), QString("critical"));
        QCOMPARE(items->at(1).extra.value("sev").toString(), QString("high"));
        QCOMPARE(items->at(2).extra.value("sev").toString(), QString("medium"));
        QCOMPARE(items->at(0).time, utc("2026-12-16T07:00:00Z"));
        // A CVE is known only when the title names it.
        QCOMPARE(items->at(0).extra.value("cve").toString(), QString());
        QCOMPARE(items->at(1).extra.value("cve").toString(), QString("CVE-2026-190020"));
    }

    void readsPaloAltosAdvisories() {
        const auto items = Parse::vendorAdvisories(fixture("paloalto.xml"), "paloalto");
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 3);
        // Its title carries the id and the severity, which are taken out of it.
        QCOMPARE(items->at(0).title, QString("Informational Bulletin: A Made-Up Assessment"));
        QCOMPARE(items->at(0).extra.value("name").toString(), QString("PAN-SA-2026-0901"));
        QCOMPARE(items->at(0).extra.value("sev").toString(), QString("info"));
        QCOMPARE(items->at(0).extra.value("cve").toString(), QString());
        QCOMPARE(items->at(0).time, utc("2026-12-18T02:00:00Z"));
        QCOMPARE(items->at(1).title, QString("PAN-OS: A Made-Up Signature Validation Vulnerability"));
        QCOMPARE(items->at(1).extra.value("sev").toString(), QString("high"));
        QCOMPARE(items->at(1).extra.value("cve").toString(), QString("CVE-2026-190030"));
        QCOMPARE(items->at(2).title, QString("A Made-Up Product: Remote Code Execution (RCE)"));
        QCOMPARE(items->at(2).extra.value("sev").toString(), QString("critical"));
    }

    void vendorAdvisoriesOnABadDay() {
        for (const char *vendor : {"cisco", "fortinet", "paloalto"}) {
            QVERIFY(!Parse::vendorAdvisories("", vendor));
            QVERIFY(!Parse::vendorAdvisories("<html><body>Access Denied</body></html>", vendor));
            // A feed with nothing in it is still the feed.
            const auto none = Parse::vendorAdvisories("<rss version=\"2.0\"><channel></channel></rss>", vendor);
            QVERIFY(none.has_value());
            QVERIFY(none->isEmpty());
        }
        QVERIFY(!Parse::vendorAdvisories(fixture("cisco.xml"), "somebody"));
        // Cut short, what was whole is kept.
        const QByteArray whole = fixture("cisco.xml");
        const auto cut = Parse::vendorAdvisories(whole.left(whole.indexOf("Made-Up Controller")), "cisco");
        QVERIFY(cut.has_value());
        QCOMPARE(cut->size(), 1);
        // A title, a severity and a link are somebody's text: an item with
        // no web link or no date is left out, and an unknown severity is none.
        const QByteArray odd = "<rss version=\"2.0\"><channel>"
            "<item><title>CVE-2026-1 Thing (Severity: SPICY)</title><pubDate>2026-12-18T02:00:00.000Z</pubDate><link>https://security.paloaltonetworks.com/CVE-2026-1</link></item>"
            "<item><title>No link (Severity: HIGH)</title><pubDate>2026-12-18T02:00:00.000Z</pubDate><link>javascript:alert(1)</link></item>"
            "<item><title>No date (Severity: HIGH)</title><link>https://security.paloaltonetworks.com/x</link></item>"
            "</channel></rss>";
        const auto kept = Parse::vendorAdvisories(odd, "paloalto");
        QVERIFY(kept.has_value());
        QCOMPARE(kept->size(), 1);
        QCOMPARE(kept->first().extra.value("sev").toString(), QString());
        // "CVE-2026-1" is too short to be one.
        QCOMPARE(kept->first().extra.value("cve").toString(), QString());
    }

    void readsAnAtomFeed() {
        const auto items = Parse::feed(fixture("atom.xml"), "VENDOR");
        QVERIFY(items.has_value());
        // The entry that links nowhere on the web is left out.
        QCOMPARE(items->size(), 2);
        const Item &first = items->first();
        QCOMPARE(first.title, QString("A Made-Up Flaw in the Example Router\u2019s Web Console"));
        // The page to read, not the entry's own address in the feed.
        QCOMPARE(first.url, QString("https://blog.vendor.example/2026/12/router-console"));
        QCOMPARE(first.source, QString("VENDOR"));
        // When it was published, not when it was last touched.
        QCOMPARE(first.time, utc("2026-12-18T06:30:00Z"));
        // An offset is read, and an entry with no publication date goes by its update.
        QCOMPARE(items->at(1).time, utc("2026-12-16T10:00:00Z"));

        // Something else that is XML is no feed.
        QVERIFY(!Parse::feed("<?xml version=\"1.0\"?><feed><entry/></feed>", "X"));
        QVERIFY(!Parse::feed("<html><body>Not found</body></html>", "X"));
        // Cut short, it keeps what was whole.
        const QByteArray whole = fixture("atom.xml");
        const auto cut = Parse::feed(whole.left(whole.indexOf("Quarterly")), "VENDOR");
        QVERIFY(cut.has_value());
        QCOMPARE(cut->size(), 1);
    }

    void readsTheNewestReleasesVersion() {
        QCOMPARE(Parse::release(fixture("release.json")), std::optional<QString>("0.2.0"));
        QCOMPARE(Parse::release("{\"tag_name\":\"1.10.3\"}"), std::optional<QString>("1.10.3"));
    }

    void aReleaseOnABadDay() {
        QVERIFY(!Parse::release(""));
        QVERIFY(!Parse::release("<html><body>Sign in</body></html>"));
        QVERIFY(!Parse::release("[]"));
        QVERIFY(!Parse::release("{\"message\":\"Not Found\"}"));
        // A tag is somebody's text: only a version's shape is one.
        QVERIFY(!Parse::release("{\"tag_name\":\"nightly\"}"));
        QVERIFY(!Parse::release("{\"tag_name\":\"v1.2.3; rm -rf\"}"));
        QVERIFY(!Parse::release("{\"tag_name\":\"v1\"}"));
        QVERIFY(!Parse::release("{\"tag_name\":12}"));
        QVERIFY(!Parse::release(fixture("release.json").left(40)));
    }

    void epssOnABadDay() {
        // FIRST leaves out a CVE it has no score for, and that is an answer.
        const auto none = Parse::epss("{\"status\":\"OK\",\"total\":0,\"data\":[]}", "CVE-2026-151754");
        QVERIFY(none.has_value());
        QVERIFY(none->isEmpty());
        // Another CVE's score is not this one's.
        QVERIFY(Parse::epss(fixture("epss.json"), "CVE-2026-15175")->isEmpty());

        QVERIFY(!Parse::epss("", "CVE-2026-151754").has_value());
        QVERIFY(!Parse::epss("<html>Service unavailable</html>", "CVE-2026-151754").has_value());
        QVERIFY(!Parse::epss("{\"data\":\"none\"}", "CVE-2026-151754").has_value());
        QVERIFY(!Parse::epss(fixture("epss.json").left(150), "CVE-2026-151754").has_value());
        for (const char *wrong : {"\"1.5\"", "\"-0.1\"", "\"high\"", "null", "\"nan\""}) {
            const QByteArray body = "{\"data\":[{\"cve\":\"CVE-2026-151754\",\"epss\":" + QByteArray(wrong) + ",\"percentile\":\"0.5\"}]}";
            QVERIFY2(!Parse::epss(body, "CVE-2026-151754").has_value(), wrong);
        }
        // A date that is not one is left out, not shown.
        const auto odd = Parse::epss("{\"data\":[{\"cve\":\"CVE-2026-1\",\"epss\":\"0.1\",\"percentile\":\"0.2\",\"date\":\"<b>now</b>\"}]}", "CVE-2026-1");
        QCOMPARE(odd->value("date").toString(), QString());
    }

    void theKevCatalogOnABadDay() {
        QVERIFY(!Parse::kev({}).has_value());
        QVERIFY(!Parse::kev(errorPage).has_value());
        QVERIFY(!Parse::kev("[]").has_value());
        QVERIFY(!Parse::kev(fixture("kev.json").left(2000)).has_value());

        const auto items = Parse::kev(json("{'vulnerabilities': ["
                                           "{'cveID': 'CVE-2026-1/../../x', 'dateAdded': '2026-12-17'},"
                                           "{'cveID': 'CVE-2026-12345', 'dateAdded': 'not a date'},"
                                           // An id is the id and nothing after it, of a length one could be.
                                           "{'cveID': 'CVE-2026-12346\\n', 'dateAdded': '2026-12-17'},"
                                           "{'cveID': 'CVE-2026-1234567890123', 'dateAdded': '2026-12-17'},"
                                           "{'cveID': 'CVE-2026-12345', 'dateAdded': '2026-12-17', 'dueDate': 'soon'}"
                                           "]}"));
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 1);
        QCOMPARE(items->first().extra.value("due").toString(), QString());
    }

    void readsCtfs() {
        const auto items = Parse::ctfs(fixture("ctf.json"));
        QVERIFY(items.has_value());
        QCOMPARE(items->size(), 4);
        const Item &last = items->last();
        QCOMPARE(last.id, QString("ctf:3472"));
        QCOMPARE(last.title, QString("BackdoorCTF 2026"));
        QCOMPARE(last.url, QString("https://ctftime.org/event/3472/"));
        QCOMPARE(last.time, utc("2026-12-19T12:00:00Z"));
        QVERIFY(last.extra.value("finish").toInteger() > last.time);
        QCOMPARE(last.extra.value("format").toString(), QString("Jeopardy"));
        QCOMPARE(last.extra.value("weight").toDouble(), 77.38);
        QCOMPARE(last.extra.value("onsite").toBool(), false);
        QCOMPARE(items->first().extra.value("onsite").toBool(), true);

        QVERIFY(!Parse::ctfs({}).has_value());
        QVERIFY(!Parse::ctfs(errorPage).has_value());
        // No events in the next two weeks is an answer.
        QVERIFY(Parse::ctfs("[]").has_value());
        QVERIFY(Parse::ctfs("[]")->isEmpty());
    }

    void readsThreatIntel() {
        QCOMPARE(Parse::infocon(fixture("infocon.json")), std::optional<QString>("green"));
        QCOMPARE(Parse::infocon(json("{'status': 'ORANGE'}")), std::optional<QString>("orange"));
        QVERIFY(!Parse::infocon(json("{'status': '<b>purple</b>'}")).has_value());
        QVERIFY(!Parse::infocon(errorPage).has_value());

        const auto ports = Parse::topPorts(fixture("ports.json"));
        QVERIFY(ports.has_value());
        QCOMPARE(ports->size(), 6);
        QCOMPARE(ports->first().toObject().value("port").toInt(), 23);
        QCOMPARE(ports->first().toObject().value("records").toInteger(), 342155);
        // Early in the day the answer has a date and no ranks yet.
        QVERIFY(Parse::topPorts(json("{'date':'2026-12-18','limit':6}")).has_value());
        QVERIFY(Parse::topPorts(json("{'date':'2026-12-18','limit':6}"))->isEmpty());
        QVERIFY(!Parse::topPorts(errorPage).has_value());
        QCOMPARE(Parse::topPorts(json("{'0': {'targetport': 70000, 'records': 5}}"))->size(), 0);

        QCOMPARE(Parse::onlineBotnetServers(fixture("feodo.json")), std::optional<int>(1));
        QCOMPARE(Parse::onlineBotnetServers("[]"), std::optional<int>(0));
        QVERIFY(!Parse::onlineBotnetServers(errorPage).has_value());
        QVERIFY(!Parse::onlineBotnetServers("{}").has_value());
    }
};

QTEST_MAIN(ParseTests)
#include "parse_tests.moc"
