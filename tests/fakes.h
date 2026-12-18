#pragma once

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "notices.h"
#include "transport.h"

// A recorded answer from tests/fixtures.
inline QByteArray fixture(const QString &name) {
    QFile file(QFINDTESTDATA("tests/fixtures/" + name));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

inline qint64 utc(const QString &iso) {
    return QDateTime::fromString(iso, Qt::ISODate).toSecsSinceEpoch();
}

// CISA's catalog with more CVEs than the fixture has, each added on `date`.
inline QByteArray kevWith(const QStringList &cves, const QString &vendor, const QString &product, const QString &date) {
    QJsonObject catalog = QJsonDocument::fromJson(fixture("kev.json")).object();
    QJsonArray entries = catalog.value("vulnerabilities").toArray();
    for (const QString &cve : cves) {
        entries.prepend(QJsonObject{
            {"cveID", cve},
            {"vendorProject", vendor},
            {"product", product},
            {"vulnerabilityName", vendor + ' ' + product + " Made-Up Vulnerability"},
            {"dateAdded", date},
            {"dueDate", "2027-01-08"},
            {"knownRansomwareCampaignUse", "Unknown"},
        });
    }
    catalog.insert("vulnerabilities", entries);
    return QJsonDocument(catalog).toJson();
}

// A site's feed with one more headline on top, published at fixtureMorning()
// less an hour.
inline QByteArray feedWith(const QString &name, const QString &title, const QString &link) {
    QByteArray feed = fixture(name);
    const QByteArray item = "<item><title>" + title.toUtf8() + "</title><link>" + link.toUtf8()
                            + "</link><pubDate>Fri, 18 Dec 2026 07:00:00 +0000</pubDate></item>\n";
    return feed.insert(feed.indexOf("<item>"), item);
}

// Notices, kept to look at.
class FakeNotices : public Notices {
public:
    QList<Notice> shown;
    void show(const Notice &notice) override { shown << notice; }
};

// The morning after the fixtures were recorded: every item in them is past.
inline qint64 fixtureMorning() {
    return utc("2026-12-18T08:00:00Z");
}

// The network, played back: each address answers what it was given, at once,
// and every request is kept to look at. An address nobody set does not answer.
class FakeTransport : public Transport {
public:
    QList<Request> requests;

    void get(const Request &request, Done done) override {
        requests << request;
        const QString address = request.url.host() + request.url.path() + '?' + request.url.query();
        QString best;
        for (auto it = m_answers.constBegin(); it != m_answers.constEnd(); ++it)
            if (address.startsWith(it.key()) && it.key().size() > best.size())
                best = it.key();
        Response none;
        none.error = "no route";
        done(best.isEmpty() ? none : m_answers.value(best));
    }

    // `address` is a host and the start of a path, as far as it needs to go.
    void answer(const QString &address, const QByteArray &body, int status = 200, const QByteArray &etag = {}) {
        Response response;
        response.status = status;
        response.body = body;
        response.etag = etag;
        m_answers.insert(address, response);
    }

    // Every source answers with its recorded fixture.
    void serveFixtures() {
        answer("feeds.feedburner.com/TheHackersNews", fixture("thn.xml"));
        answer("krebsonsecurity.com/feed/", fixture("krebs.xml"));
        answer("www.darkreading.com/rss.xml", fixture("dr.xml"));
        answer("therecord.media/feed", fixture("rec.xml"));
        answer("securityaffairs.com/feed", fixture("sa.xml"));
        answer("seclists.org/rss/oss-sec.rss", fixture("oss.xml"), 200, "\"oss-1\"");
        answer("api.github.com/advisories?ecosystem=npm", fixture("advisories-npm.json"));
        answer("api.github.com/advisories", "[]");
        answer("www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json", fixture("kev.json"),
               200, "\"kev-1\"");
        answer("sec.cloudapps.cisco.com/security/center/psirtrss20/CiscoSecurityAdvisory.xml", fixture("cisco.xml"));
        answer("filestore.fortinet.com/fortiguard/rss/ir.xml", fixture("fortinet.xml"));
        answer("security.paloaltonetworks.com/rss.xml", fixture("paloalto.xml"));
        answer("ctftime.org/api/v1/events/", fixture("ctf.json"));
        answer("isc.sans.edu/api/infocon", fixture("infocon.json"));
        answer("isc.sans.edu/api/topports/records/6/", fixture("ports.json"));
        answer("feodotracker.abuse.ch/downloads/ipblocklist.json", fixture("feodo.json"));
        // Nothing has been released, as far as most tests know.
        answer("api.github.com/repos/umibear/secops/releases/latest", "{\"message\":\"Not Found\"}", 404);
    }

    // How many requests went to addresses starting like this.
    int asked(const QString &address) const {
        int count = 0;
        for (const Request &request : requests)
            if ((request.url.host() + request.url.path() + '?' + request.url.query()).startsWith(address))
                ++count;
        return count;
    }

    QByteArray header(const QString &address, const QByteArray &name) const {
        for (auto it = requests.crbegin(); it != requests.crend(); ++it)
            if ((it->url.host() + it->url.path()).startsWith(address))
                for (const auto &header : it->headers)
                    if (header.first == name)
                        return header.second;
        return {};
    }

private:
    QHash<QString, Response> m_answers;
};
