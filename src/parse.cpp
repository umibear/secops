#include "parse.h"

#include <QDateTime>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>
#include <QXmlStreamReader>

namespace {

// A headline is a line or three; anything longer is a mistake or an attack.
const int maxTitle = 300;
// No real link is this long, and one that is would be kept as a row's name.
const int maxLink = 2048;
// The busiest feed lists a hundred or two; one that lists more is cut here,
// its first items kept.
const int maxEntries = 500;

struct Entry {
    QString title, link, description, date, guid;
};

// Text as it will be read: a control character is a space, and the marks
// that turn the direction of what follows them are left out, so a title
// cannot be made to read as another than the one that was written.
QString visible(const QString &text) {
    QString kept;
    kept.reserve(text.size());
    for (const QChar c : text) {
        const char16_t code = c.unicode();
        if ((code >= 0x202A && code <= 0x202E) || (code >= 0x2066 && code <= 0x2069))
            continue;
        kept += c.category() == QChar::Other_Control ? QChar(' ') : c;
    }
    return kept;
}

QString clean(const QString &text) {
    return visible(Parse::decodeEntities(text)).simplified().left(maxTitle);
}

// A paragraph rather than a title: the same cleaning, more room.
QString cleanText(const QString &text) {
    return visible(Parse::decodeEntities(text)).simplified().left(1200);
}

// "Fri, 18 Dec 2026 11:34:58 +0530" as seconds since the epoch, or 0. Feeds
// write UTC as a name, which Qt's RFC 2822 reader does not take.
qint64 feedTime(const QString &text) {
    static const QRegularExpression utc("\\s+(?:GMT|UTC|UT|Z)$");
    QString date = text.simplified();
    date.replace(utc, " +0000");
    QDateTime time = QDateTime::fromString(date, Qt::RFC2822Date);
    // Atom, and a feed or two that calls itself RSS, write ISO 8601.
    if (!time.isValid())
        time = QDateTime::fromString(text.trimmed(), Qt::ISODateWithMs);
    return time.isValid() ? time.toSecsSinceEpoch() : 0;
}

qint64 isoTime(const QString &text) {
    const QDateTime time = QDateTime::fromString(text, Qt::ISODate);
    return time.isValid() ? time.toSecsSinceEpoch() : 0;
}

// The items of an RSS 2.0 document. Only <rss> is taken for a feed, and an
// item counts once it has closed, so a feed cut off half way gives the items
// that arrived whole.
std::optional<QList<Entry>> readRss(const QByteArray &data) {
    static const QLatin1String atomSpace("http://www.w3.org/2005/Atom");
    QXmlStreamReader xml(data);
    enum { Unknown, Rss, Atom } dialect = Unknown;
    QList<Entry> entries;
    while (!xml.atEnd() && entries.size() < maxEntries) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (dialect == Unknown) {
            if (xml.name() == u"rss")
                dialect = Rss;
            else if (xml.name() == u"feed" && xml.namespaceUri() == atomSpace)
                dialect = Atom;
            else
                return std::nullopt;
            continue;
        }
        if (dialect == Atom) {
            if (xml.name() != u"entry" || xml.namespaceUri() != atomSpace)
                continue;
            Entry entry;
            QString updated;
            while (xml.readNextStartElement()) {
                const bool own = xml.namespaceUri() == atomSpace;
                if (own && xml.name() == u"title") {
                    entry.title = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                } else if (own && xml.name() == u"link") {
                    // An entry links to several things; the page to read is
                    // the one marked as the alternate, or not marked at all.
                    const auto rel = xml.attributes().value("rel");
                    if (entry.link.isEmpty() && (rel.isEmpty() || rel == u"alternate"))
                        entry.link = xml.attributes().value("href").toString().trimmed();
                    xml.skipCurrentElement();
                } else if (own && xml.name() == u"published") {
                    entry.date = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                } else if (own && xml.name() == u"updated") {
                    updated = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                } else {
                    xml.skipCurrentElement();
                }
            }
            if (entry.date.isEmpty())
                entry.date = updated;
            if (!xml.hasError())
                entries << entry;
            continue;
        }
        if (xml.name() != u"item" || !xml.namespaceUri().isEmpty())
            continue;
        Entry entry;
        while (xml.readNextStartElement()) {
            // media:title and its like are other things than the item's own.
            const bool own = xml.namespaceUri().isEmpty();
            if (own && xml.name() == u"title")
                entry.title = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (own && xml.name() == u"link")
                entry.link = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            else if (own && xml.name() == u"description")
                entry.description = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (own && xml.name() == u"pubDate")
                entry.date = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (own && xml.name() == u"guid")
                entry.guid = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            else
                xml.skipCurrentElement();
        }
        if (!xml.hasError())
            entries << entry;
    }
    if (dialect == Unknown)
        return std::nullopt;
    return entries;
}

std::optional<QJsonDocument> readJson(const QByteArray &data) {
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError)
        return std::nullopt;
    return document;
}

} // namespace

QString Parse::decodeEntities(const QString &text) {
    static const QHash<QString, QString> named{
        {"amp", "&"},      {"lt", "<"},       {"gt", ">"},       {"quot", "\""},    {"apos", "'"},
        {"nbsp", " "},     {"ndash", "–"},    {"mdash", "—"},    {"lsquo", "‘"},    {"rsquo", "’"},
        {"ldquo", "“"},    {"rdquo", "”"},    {"hellip", "…"},
    };
    static const QRegularExpression entity("&(#[xX][0-9a-fA-F]{1,6}|#[0-9]{1,7}|[a-zA-Z]{2,8});");
    QString decoded;
    qsizetype from = 0;
    for (auto it = entity.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        decoded += QStringView(text).mid(from, match.capturedStart() - from);
        from = match.capturedEnd();
        const QString name = match.captured(1);
        if (name.startsWith('#')) {
            const bool hex = name.size() > 1 && name[1].toLower() == 'x';
            const char32_t code = name.mid(hex ? 2 : 1).toUInt(nullptr, hex ? 16 : 10);
            // A control character or a number that is no character becomes a space.
            const bool character = code >= 0x20 && code <= 0x10FFFF && !(code >= 0xD800 && code <= 0xDFFF)
                                   && !(code >= 0x7F && code < 0xA0);
            decoded += character ? QString::fromUcs4(&code, 1) : QString(" ");
        } else if (const auto known = named.constFind(name); known != named.constEnd()) {
            decoded += *known;
        } else {
            decoded += match.captured(0);
        }
    }
    decoded += QStringView(text).mid(from);
    return decoded;
}

bool Parse::isWebUrl(const QString &url) {
    if (url.size() > maxLink)
        return false;
    const QUrl parsed(url, QUrl::StrictMode);
    return parsed.isValid() && !parsed.host().isEmpty() && (parsed.scheme() == "http" || parsed.scheme() == "https");
}

std::optional<QList<Item>> Parse::feed(const QByteArray &xml, const QString &source) {
    const auto entries = readRss(xml);
    if (!entries)
        return std::nullopt;
    QList<Item> items;
    for (const Entry &entry : *entries) {
        Item item;
        item.id = item.url = entry.link;
        item.kind = "news";
        item.source = source;
        item.title = clean(entry.title);
        item.time = feedTime(entry.date);
        if (isWebUrl(item.url) && !item.title.isEmpty() && item.time > 0)
            items << item;
    }
    return items;
}

std::optional<QList<Item>> Parse::ossSecurity(const QByteArray &xml) {
    static const QRegularExpression cvss("CVSS[^:]{0,12}:\\s*([0-9.]+)(?:\\s*\\((\\w+)\\))?");
    static const QRegularExpression severity("Severity:\\s*([A-Za-z]+)");
    const auto entries = readRss(xml);
    if (!entries)
        return std::nullopt;
    QList<Item> items;
    for (const Entry &entry : *entries) {
        Item item;
        item.id = item.url = entry.link;
        item.kind = "oss";
        item.source = "OSS-SEC";
        item.title = clean(entry.title);
        item.time = feedTime(entry.date);
        if (!isWebUrl(item.url) || item.title.isEmpty() || item.time <= 0)
            continue;
        // A post states its severity as a CVSS score with a word after it,
        // or on a line of its own.
        const QRegularExpressionMatch scored = cvss.match(entry.description);
        QString word = scored.captured(2);
        if (word.isEmpty())
            word = severity.match(entry.description).captured(1);
        item.extra = {{"sev", word.toLower()}, {"score", scored.captured(1)}};
        items << item;
    }
    return items;
}

std::optional<QList<Item>> Parse::advisories(const QByteArray &json, const QString &ecosystem) {
    // \z and not $, which would let a line break follow the id.
    static const QRegularExpression ghsa("^GHSA(?:-[a-z0-9]{4}){3}\\z");
    static const QStringList severities{"critical", "high", "medium", "low"};
    const auto document = readJson(json);
    if (!document || !document->isArray())
        return std::nullopt;
    QList<Item> items;
    for (const QJsonValue &value : document->array()) {
        const QJsonObject advisory = value.toObject();
        Item item;
        item.id = advisory.value("ghsa_id").toString();
        item.kind = "advisory";
        item.source = ecosystem;
        item.title = clean(advisory.value("summary").toString());
        item.time = isoTime(advisory.value("published_at").toString());
        if (!ghsa.match(item.id).hasMatch() || item.title.isEmpty() || item.time <= 0)
            continue;
        // The link is built from the checked id rather than taken as sent.
        item.url = "https://github.com/advisories/" + item.id;
        const QJsonObject first = advisory.value("vulnerabilities").toArray().first().toObject();
        const QString sev = advisory.value("severity").toString().toLower();
        item.extra = {
            {"cve", clean(advisory.value("cve_id").toString())},
            {"sev", severities.contains(sev) ? sev : QString()},
            {"pkg", clean(first.value("package").toObject().value("name").toString())},
            {"fixed", clean(first.value("first_patched_version").toString())},
        };
        items << item;
    }
    return items;
}

std::optional<QList<Item>> Parse::kev(const QByteArray &json) {
    // A CVE's number has four digits or more; twelve is far past any there is.
    static const QRegularExpression cve("^CVE-[0-9]{4}-[0-9]{4,12}\\z");
    const auto document = readJson(json);
    if (!document || !document->object().value("vulnerabilities").isArray())
        return std::nullopt;
    QList<Item> items;
    for (const QJsonValue &value : document->object().value("vulnerabilities").toArray()) {
        const QJsonObject entry = value.toObject();
        const QString id = entry.value("cveID").toString();
        const QDate added = QDate::fromString(entry.value("dateAdded").toString(), Qt::ISODate);
        if (!cve.match(id).hasMatch() || !added.isValid())
            continue;
        Item item;
        item.id = "kev:" + id;
        item.kind = "kev";
        item.source = "KEV";
        item.title = clean(entry.value("vulnerabilityName").toString());
        item.url = "https://nvd.nist.gov/vuln/detail/" + id;
        item.time = added.startOfDay(QTimeZone::UTC).toSecsSinceEpoch();
        const QDate due = QDate::fromString(entry.value("dueDate").toString(), Qt::ISODate);
        item.extra = {
            {"cve", id},
            {"vendor", clean(entry.value("vendorProject").toString())},
            {"product", clean(entry.value("product").toString())},
            {"due", due.isValid() ? due.toString(Qt::ISODate) : QString()},
            {"ransom", entry.value("knownRansomwareCampaignUse").toString() == "Known"},
            {"about", cleanText(entry.value("shortDescription").toString())},
            {"action", cleanText(entry.value("requiredAction").toString())},
        };
        items << item;
    }
    return items;
}

std::optional<QList<Item>> Parse::ctfs(const QByteArray &json) {
    const auto document = readJson(json);
    if (!document || !document->isArray())
        return std::nullopt;
    QList<Item> items;
    for (const QJsonValue &value : document->array()) {
        const QJsonObject event = value.toObject();
        const qint64 id = event.value("id").toInteger();
        Item item;
        item.id = "ctf:" + QString::number(id);
        item.kind = "ctf";
        item.source = "CTFTIME";
        item.title = clean(event.value("title").toString());
        item.url = "https://ctftime.org/event/" + QString::number(id) + "/";
        item.time = isoTime(event.value("start").toString());
        const qint64 finish = isoTime(event.value("finish").toString());
        if (id <= 0 || item.title.isEmpty() || item.time <= 0 || finish < item.time)
            continue;
        item.extra = {
            {"finish", finish},
            {"format", clean(event.value("format").toString())},
            {"weight", event.value("weight").toDouble()},
            {"onsite", event.value("onsite").toBool()},
        };
        items << item;
    }
    return items;
}

std::optional<QString> Parse::infocon(const QByteArray &json) {
    static const QStringList levels{"green", "yellow", "orange", "red"};
    const auto document = readJson(json);
    const QString level = document ? document->object().value("status").toString().toLower() : QString();
    if (!levels.contains(level))
        return std::nullopt;
    return level;
}

std::optional<QJsonArray> Parse::topPorts(const QByteArray &json) {
    const auto document = readJson(json);
    if (!document || !document->isObject())
        return std::nullopt;
    // The ranks are the object's keys "0", "1", … beside its date and limit.
    QJsonArray ports;
    const QJsonObject object = document->object();
    for (int rank = 0; rank < 20 && object.value(QString::number(rank)).isObject(); ++rank) {
        const QJsonObject entry = object.value(QString::number(rank)).toObject();
        const int port = entry.value("targetport").toInt(-1);
        const qint64 records = entry.value("records").toInteger(-1);
        if (port >= 0 && port <= 65535 && records >= 0)
            ports << QJsonObject{{"port", port}, {"records", records}};
    }
    return ports;
}

std::optional<int> Parse::onlineBotnetServers(const QByteArray &json) {
    const auto document = readJson(json);
    if (!document || !document->isArray())
        return std::nullopt;
    int online = 0;
    for (const QJsonValue &server : document->array())
        if (server.toObject().value("status").toString() == "online")
            ++online;
    return online;
}

std::optional<QJsonObject> Parse::epss(const QByteArray &json, const QString &cve) {
    const auto document = readJson(json);
    if (!document || !document->object().value("data").isArray())
        return std::nullopt;
    static const QRegularExpression day("^[0-9]{4}-[0-9]{2}-[0-9]{2}");
    for (const QJsonValue &value : document->object().value("data").toArray()) {
        const QJsonObject entry = value.toObject();
        if (entry.value("cve").toString().compare(cve, Qt::CaseInsensitive) != 0)
            continue;
        // FIRST writes both numbers as text; either way they are parts of one.
        bool scored = false, ranked = false;
        const double score = entry.value("epss").toVariant().toDouble(&scored);
        const double percentile = entry.value("percentile").toVariant().toDouble(&ranked);
        if (!scored || !ranked || !(score >= 0 && score <= 1) || !(percentile >= 0 && percentile <= 1))
            return std::nullopt;
        return QJsonObject{
            {"score", score},
            {"percentile", percentile},
            {"date", day.match(entry.value("date").toString()).captured(0)},
        };
    }
    return QJsonObject();
}

std::optional<QString> Parse::release(const QByteArray &json) {
    const auto document = readJson(json);
    if (!document)
        return std::nullopt;
    // Only what could be one of this app's versions is taken for one.
    static const QRegularExpression version("^v?([0-9]{1,4}(?:\\.[0-9]{1,4}){1,3})\\z");
    const QRegularExpressionMatch tag = version.match(document->object().value("tag_name").toString());
    if (!tag.hasMatch())
        return std::nullopt;
    return tag.captured(1);
}

QString Parse::vendorName(const QString &vendor) {
    return vendor == "cisco" ? "Cisco Systems, Inc." : vendor == "fortinet" ? "Fortinet"
         : vendor == "paloalto" ? "Palo Alto Networks" : vendor;
}

std::optional<QList<Item>> Parse::vendorAdvisories(const QByteArray &xml, const QString &vendor) {
    const auto entries = readRss(xml);
    if (!entries)
        return std::nullopt;
    static const QRegularExpression anyCve("\\bCVE-[0-9]{4}-[0-9]{4,}\\b");
    static const QRegularExpression ciscoRating("Security Impact Rating:\\s*([A-Za-z]+)");
    static const QRegularExpression ciscoCves("CVE:\\s*(CVE-[0-9]{4}-[0-9]{4,}(?:\\s*,\\s*CVE-[0-9]{4}-[0-9]{4,})*)");
    static const QRegularExpression fortinetScore("CVSSv3 Score:\\s*(?:<[^>]*>\\s*)*([0-9]{1,2}(?:\\.[0-9])?)");
    static const QRegularExpression paloAltoTitle("^(\\S+)\\s+(.*?)\\s*\\(Severity:\\s*([A-Za-z]+)\\)$");
    static const QStringList severities{"critical", "high", "medium", "low"};

    QList<Item> items;
    for (const Entry &entry : *entries) {
        Item item;
        item.kind = "advisory";
        item.source = vendor;
        item.title = clean(entry.title);
        item.url = entry.link;
        item.time = feedTime(entry.date);
        QString severity;
        QStringList cves;
        if (vendor == "cisco") {
            // The link carries tracking; the guid is the advisory's address.
            if (isWebUrl(entry.guid))
                item.url = entry.guid;
            severity = ciscoRating.match(entry.description).captured(1).toLower();
            cves = ciscoCves.match(entry.description).captured(1).remove(' ').split(',', Qt::SkipEmptyParts);
            // "2026-12-17 19:43:20.0", in no zone it names: taken as UTC.
            QDateTime updated = QDateTime::fromString(entry.date.trimmed().left(19), "yyyy-MM-dd HH:mm:ss");
            updated.setTimeZone(QTimeZone::UTC);
            item.time = updated.isValid() ? updated.toSecsSinceEpoch() : 0;
        } else if (vendor == "fortinet") {
            // It gives a score and no word for it; the bands are its own.
            bool scored = false;
            const double score = fortinetScore.match(entry.description).captured(1).toDouble(&scored);
            if (scored && score <= 10)
                severity = score >= 9 ? "critical" : score >= 7 ? "high" : score >= 4 ? "medium" : score > 0 ? "low" : "";
            auto named = anyCve.globalMatch(item.title);
            while (named.hasNext())
                cves << named.next().captured(0);
        } else if (vendor == "paloalto") {
            // "CVE-2026-1 PAN-OS: What Is Wrong (Severity: HIGH)".
            const QRegularExpressionMatch parts = paloAltoTitle.match(item.title);
            if (parts.hasMatch()) {
                item.title = parts.captured(2);
                severity = parts.captured(3).toLower();
                if (anyCve.match(parts.captured(1)).capturedLength() == parts.capturedLength(1))
                    cves << parts.captured(1);
            }
        } else {
            return std::nullopt;
        }
        if (!isWebUrl(item.url) || item.title.isEmpty() || item.time <= 0)
            continue;
        // What the vendor calls it: the last part of its address.
        const QString name = QUrl(item.url).path().section('/', -1).left(60);
        item.id = item.url;
        item.extra = {
            {"sev", severities.contains(severity) ? severity : severity.startsWith("info") ? "info" : ""},
            {"cve", cves.value(0)},
            {"cves", cves.join(' ')},
            {"name", name},
            // Whose it is, which is also what a watchlist word is matched against.
            {"vendor", vendorName(vendor)},
            {"pkg", QString()},
            {"fixed", QString()},
        };
        items << item;
    }
    return items;
}
