#include "fetcher.h"

#include <QDate>
#include <QDateTime>
#include <QCryptographicHash>
#include <QHash>
#include <QJsonDocument>
#include <QTimeZone>
#include <QUrlQuery>
#include <algorithm>

#include "parse.h"

namespace {

const int minute = 60, hour = 3600, day = 86400;

// Stored validators belong to the parsers that read their bodies. A change to
// what a parser keeps raises this, so every source is read in full once more.
const QString parsers = "2";

// A link names a row only among the rows of the source that listed it. Each
// such row goes by its source and the link, so no feed can write over a row
// that is another's by listing the same link.
QString ownedBy(const QString &source) {
    return source + ' ';
}

QList<Item> owned(QList<Item> items, const QString &source) {
    for (Item &item : items)
        item.id = ownedBy(source) + item.id;
    return items;
}

} // namespace

// Saves what a source sent. The first time a source answers, what is older
// than a week arrives read, so a new installation opens on the week's news
// and not on three months of it; the rest is still there to read and search.
void Fetcher::keep(const QString &source, QList<Item> items, qint64 now) {
    // A date ahead of the clock would sit at the top of a list for good.
    for (Item &item : items)
        item.time = qMin(item.time, now);
    const QStringList added = m_store->save(items);

    if (!m_store->value("filled:" + source).isEmpty()) {
        QList<Item> fresh;
        for (const Item &item : std::as_const(items)) {
            // Something old that a source lists late is no news.
            if (added.contains(item.id) && item.time >= now - 7 * day)
                fresh << item;
        }
        if (!fresh.isEmpty())
            emit arrived(fresh);
        return;
    }
    QStringList old;
    for (const Item &item : std::as_const(items)) {
        if (item.time < now - 7 * day)
            old << item.id;
    }
    m_store->setRead(old, true);
    m_store->setValue("filled:" + source, "1");
}

Fetcher::Fetcher(Store *store, Transport *transport, Clock clock, QObject *parent)
    : QObject(parent), m_store(store), m_transport(transport), m_clock(std::move(clock)) {
    for (const Feed &feed : builtIn())
        if (feed.id != "oss")
            addFeed(feed.id, feed.code, feed.name, feed.url);

    // The list's feed holds its last 15 posts, about a day's, so every post
    // is kept here and the threads are put together from the store.
    Source oss;
    oss.id = "oss";
    oss.name = "oss-security";
    oss.interval = 30 * minute;
    oss.url = [](qint64) { return QUrl("https://seclists.org/rss/oss-sec.rss"); };
    oss.take = [this](const QByteArray &body, qint64 now) {
        const auto items = Parse::ossSecurity(body);
        if (!items)
            return QString();
        keep("oss", owned(*items, "oss"), now);
        m_store->removeOlder("oss", now - 30 * day);
        return QString("oss");
    };
    add(oss);

    // Without a token GitHub allows 60 requests an hour; this is six at most.
    for (const QString &ecosystem : allEcosystems()) {
        Source advisories;
        advisories.id = "gh:" + ecosystem;
        advisories.name = "GitHub Advisories (" + ecosystem + ")";
        advisories.interval = hour;
        advisories.headers = {{"Accept", "application/vnd.github+json"}};
        advisories.url = [ecosystem](qint64) {
            QUrl url("https://api.github.com/advisories");
            url.setQuery(QUrlQuery{{"ecosystem", ecosystem}, {"per_page", "50"}});
            return url;
        };
        advisories.take = [this, ecosystem](const QByteArray &body, qint64 now) {
            const auto items = Parse::advisories(body, ecosystem);
            if (!items)
                return QString();
            keep("gh:" + ecosystem, *items, now);
            m_store->removeOlder("advisory", now - 180 * day);
            return QString("advisory");
        };
        add(advisories);
    }

    // Each vendor's own feed of its advisories, for those who run its gear.
    static const QHash<QString, QString> vendorFeeds{
        {"cisco", "https://sec.cloudapps.cisco.com/security/center/psirtrss20/CiscoSecurityAdvisory.xml"},
        {"fortinet", "https://filestore.fortinet.com/fortiguard/rss/ir.xml"},
        {"paloalto", "https://security.paloaltonetworks.com/rss.xml"},
    };
    for (const QString &vendor : vendors()) {
        Source advisories;
        advisories.id = "vendor:" + vendor;
        advisories.name = vendorName(vendor);
        advisories.interval = hour;
        advisories.url = [vendor](qint64) { return QUrl(vendorFeeds.value(vendor)); };
        advisories.take = [this, vendor](const QByteArray &body, qint64 now) {
            const auto items = Parse::vendorAdvisories(body, vendor);
            if (!items)
                return QString();
            keep("vendor:" + vendor, owned(*items, "vendor:" + vendor), now);
            m_store->removeOlder("advisory", now - 180 * day);
            return QString("advisory");
        };
        add(advisories);
    }

    Source kev;
    kev.id = "kev";
    kev.name = "CISA KEV";
    kev.interval = hour;
    kev.timeoutMs = 60000;
    kev.url = [](qint64) {
        return QUrl("https://www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json");
    };
    kev.take = [this](const QByteArray &body, qint64 now) {
        const auto items = Parse::kev(body);
        if (!items)
            return QString();
        keep("kev", *items, now);
        return QString("kev");
    };
    add(kev);

    // The window's reach is ten days back, so an event that has started and
    // not finished is still in the answer.
    Source ctf;
    ctf.id = "ctf";
    ctf.name = "CTFtime";
    ctf.interval = 3 * hour;
    ctf.conditional = false;
    ctf.url = [](qint64 now) {
        QUrl url("https://ctftime.org/api/v1/events/");
        url.setQuery(QUrlQuery{{"limit", "40"},
                               {"start", QString::number(now - 10 * day)},
                               {"finish", QString::number(now + 14 * day)}});
        return url;
    };
    ctf.take = [this](const QByteArray &body, qint64) {
        const auto items = Parse::ctfs(body);
        if (!items)
            return QString();
        QStringList ids;
        for (const Item &item : *items)
            ids << item.id;
        m_store->save(*items);
        m_store->removeAllBut("ctf", ids);
        return QString("ctf");
    };
    add(ctf);

    // SANS ISC can take ten seconds to answer.
    Source infocon;
    infocon.id = "infocon";
    infocon.name = "SANS ISC infocon";
    infocon.interval = 30 * minute;
    infocon.timeoutMs = 45000;
    infocon.url = [](qint64) { return QUrl("https://isc.sans.edu/api/infocon?json"); };
    infocon.take = [this](const QByteArray &body, qint64) {
        const auto level = Parse::infocon(body);
        if (!level)
            return QString();
        m_store->setValue("intel:infocon", *level);
        return QString("intel");
    };
    add(infocon);

    // Today's ranks are empty for the first hours of the UTC day and partial
    // for the rest, so the day asked for is the last whole one.
    Source ports;
    ports.id = "ports";
    ports.name = "SANS ISC ports";
    ports.interval = hour;
    ports.timeoutMs = 45000;
    ports.conditional = false;
    ports.url = [](qint64 now) {
        const QDate yesterday = QDateTime::fromSecsSinceEpoch(now, QTimeZone::UTC).date().addDays(-1);
        return QUrl("https://isc.sans.edu/api/topports/records/6/" + yesterday.toString(Qt::ISODate) + "?json");
    };
    ports.take = [this](const QByteArray &body, qint64 now) {
        const auto ranks = Parse::topPorts(body);
        if (!ranks)
            return QString();
        const QDate yesterday = QDateTime::fromSecsSinceEpoch(now, QTimeZone::UTC).date().addDays(-1);
        m_store->setValue("intel:ports", QString::fromUtf8(QJsonDocument(*ranks).toJson(QJsonDocument::Compact)));
        m_store->setValue("intel:portsDate", yesterday.toString(Qt::ISODate));
        return QString("intel");
    };
    add(ports);

    Source feodo;
    feodo.id = "feodo";
    feodo.name = "Feodo Tracker";
    feodo.interval = hour;
    feodo.url = [](qint64) { return QUrl("https://feodotracker.abuse.ch/downloads/ipblocklist.json"); };
    feodo.take = [this](const QByteArray &body, qint64) {
        const auto online = Parse::onlineBotnetServers(body);
        if (!online)
            return QString();
        m_store->setValue("intel:c2", QString::number(*online));
        return QString("intel");
    };
    add(feodo);

    // Whether a newer SecOps is out, which nothing else tells someone who
    // runs the AppImage. Before the first release there is none to find.
    Source release;
    release.id = "release";
    release.name = "GitHub releases";
    release.interval = day;
    release.optional = true;
    release.unhurried = true;
    release.headers = {{"Accept", "application/vnd.github+json"}};
    release.url = [](qint64) { return QUrl("https://api.github.com/repos/umibear/secops/releases/latest"); };
    release.take = [this](const QByteArray &body, qint64) {
        const auto version = Parse::release(body);
        if (!version)
            return QString();
        m_store->setValue("release:latest", *version);
        return QString("release");
    };
    add(release);
}

void Fetcher::add(Source source) {
    m_sources << std::move(source);
}

void Fetcher::addFeed(const QString &id, const QString &code, const QString &name, const QString &url) {
    Source feed;
    feed.id = id;
    feed.name = name;
    feed.interval = 30 * minute;
    feed.url = [url](qint64) { return QUrl(url); };
    feed.take = [this, id, code](const QByteArray &body, qint64 now) {
        const auto items = Parse::feed(body, code);
        if (!items)
            return QString();
        keep(id, owned(*items, id), now);
        m_store->removeOlder("news", now - 30 * day);
        return QString("news");
    };
    add(feed);
}

QList<Fetcher::Feed> Fetcher::builtIn() {
    return {
        {"thn", "THN", "The Hacker News", "https://feeds.feedburner.com/TheHackersNews"},
        {"krebs", "KREBS", "Krebs on Security", "https://krebsonsecurity.com/feed/"},
        {"dr", "DARKREAD", "Dark Reading", "https://www.darkreading.com/rss.xml"},
        {"rec", "RECORD", "The Record", "https://therecord.media/feed"},
        {"sa", "SECAFF", "Security Affairs", "https://securityaffairs.com/feed"},
        {"oss", "OSS-SEC", "oss-security", "https://seclists.org/rss/oss-sec.rss"},
    };
}

Fetcher::Feed Fetcher::custom(const QString &address) {
    const QUrl url(address);
    const QString host = url.host().toLower();
    // blog.vendor.example is VENDOR, news.bbc.co.uk is BBC: the name before
    // the ending, which may be two labels long.
    static const QStringList second{"co", "com", "org", "net", "ac", "gov", "edu"};
    QStringList labels = host.split('.', Qt::SkipEmptyParts);
    if (labels.size() > 1)
        labels.removeLast();
    if (labels.size() > 1 && second.contains(labels.last()))
        labels.removeLast();
    // A store edited by hand may hold something that is no address at all.
    const bool numbers = host.contains(':') || (!host.isEmpty() && host.back().isDigit());
    Feed feed;
    feed.id = "feed:" + QString::fromLatin1(QCryptographicHash::hash(address.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    feed.code = (numbers || labels.isEmpty() ? host : labels.last()).toUpper().left(10);
    feed.name = host;
    feed.url = address;
    return feed;
}

void Fetcher::setFeeds(const QStringList &urls) {
    QStringList wanted;
    for (const QString &url : urls)
        wanted << custom(url).id;
    // One taken away is no longer asked, and no longer a problem.
    for (auto it = m_sources.begin(); it != m_sources.end();) {
        if (it->id.startsWith("feed:") && !wanted.contains(it->id)) {
            setProblem(it->id, {});
            // Nor is anything of it kept: its headlines, when it was last
            // asked, what it answered with.
            m_store->removeByIdPrefix(ownedBy(it->id));
            for (const QString &about : {QString("asked:"), QString("blocked:"), QString("filled:"),
                                         "etag:" + parsers + ":", "modified:" + parsers + ":"})
                m_store->removeValue(about + it->id);
            it = m_sources.erase(it);
        } else {
            ++it;
        }
    }
    for (const QString &url : urls) {
        const Feed feed = custom(url);
        const bool known = std::any_of(m_sources.cbegin(), m_sources.cend(),
                                       [&feed](const Source &source) { return source.id == feed.id; });
        if (!known)
            addFeed(feed.id, feed.code, feed.name, feed.url);
    }
}

void Fetcher::setOff(const QStringList &ids) {
    m_off = ids;
    for (const QString &id : ids)
        setProblem(id, {});
}

void Fetcher::readSettings() {
    setEcosystems(m_store->list("ecosystems", defaultEcosystems()));
    setFeeds(m_store->list("feeds"));
    setOff(m_store->list("sourcesOff"));
    adoptRows();
}

// A store from before rows went by their source has them by the link alone.
// Each is given to the source it says it is from, once, so it stays the row
// it was: read or not, and no news to anyone.
void Fetcher::adoptRows() {
    if (m_store->value("rows") == "owned")
        return;
    for (const Feed &feed : builtIn())
        m_store->prefixIds(feed.id == "oss" ? "oss" : "news", feed.code, ownedBy(feed.id));
    for (const QString &address : m_store->list("feeds")) {
        const Feed feed = custom(address);
        m_store->prefixIds("news", feed.code, ownedBy(feed.id));
    }
    for (const QString &vendor : vendors())
        m_store->prefixIds("advisory", vendor, ownedBy("vendor:" + vendor));
    m_store->setValue("rows", "owned");
}

QStringList Fetcher::allEcosystems() {
    return {"composer", "npm", "pip", "go", "rust", "maven"};
}

void Fetcher::setEcosystems(const QStringList &ecosystems) {
    m_ecosystems = ecosystems;
}

bool Fetcher::enabled(const Source &source) const {
    if (m_off.contains(source.id))
        return false;
    if (source.id.startsWith("vendor:"))
        return m_ecosystems.contains(source.id.mid(7));
    return !source.id.startsWith("gh:") || m_ecosystems.contains(source.id.mid(3));
}

QString Fetcher::vendorName(const QString &vendor) {
    return Parse::vendorName(vendor);
}

// How long until this source may be asked again; none when it is due.
qint64 Fetcher::wait(const Source &source, qint64 now, bool asked) const {
    const qint64 blocked = m_store->value("blocked:" + source.id).toLongLong() - now;
    const qint64 last = m_store->value("asked:" + source.id).toLongLong();
    const qint64 turn = last + (asked && !source.unhurried ? qMin(minute, source.interval) : source.interval) - now;
    return qMax<qint64>(0, qMax(blocked, turn));
}

void Fetcher::fetchDue(bool asked) {
    const qint64 now = m_clock();
    for (const Source &source : std::as_const(m_sources))
        if (enabled(source) && !m_inFlight.contains(source.id) && wait(source, now, asked) == 0)
            fetch(source, now);
}

qint64 Fetcher::nextDueIn() const {
    const qint64 now = m_clock();
    qint64 next = hour;
    for (const Source &source : m_sources)
        if (enabled(source) && !m_inFlight.contains(source.id))
            next = qMin(next, wait(source, now, false));
    return next;
}

void Fetcher::fetch(const Source &source, qint64 now) {
    Request request;
    request.url = source.url(now);
    request.headers = source.headers;
    request.timeoutMs = source.timeoutMs;
    if (source.conditional) {
        const QString etag = m_store->value("etag:" + parsers + ":" + source.id);
        const QString modified = m_store->value("modified:" + parsers + ":" + source.id);
        if (!etag.isEmpty())
            request.headers << qMakePair(QByteArray("If-None-Match"), etag.toLatin1());
        else if (!modified.isEmpty())
            request.headers << qMakePair(QByteArray("If-Modified-Since"), modified.toLatin1());
    }

    // The attempt counts whatever comes of it, so a source that is down is
    // asked again at its interval and no sooner.
    m_store->setValue("asked:" + source.id, QString::number(now));
    const bool wasBusy = busy();
    m_inFlight.insert(source.id);
    if (!wasBusy)
        emit busyChanged();
    // A transport may answer before get() returns; the source is copied
    // because the answer may also come long after.
    m_transport->get(request, [this, source](const Response &response) { finished(source, response); });
}

void Fetcher::finished(const Source &source, const Response &response) {
    const qint64 now = m_clock();
    QString kind;
    if (response.status == 304) {
        setProblem(source.id, {});
    } else if (response.status == 200) {
        kind = source.take(response.body, now);
        if (kind.isEmpty()) {
            setProblem(source.id, tr("%1: the answer was not what it sends").arg(source.name));
        } else {
            setProblem(source.id, {});
            if (source.conditional) {
                m_store->setValue("etag:" + parsers + ":" + source.id, QString::fromLatin1(response.etag));
                m_store->setValue("modified:" + parsers + ":" + source.id, QString::fromLatin1(response.lastModified));
            }
        }
    } else if (response.status == 404 && source.optional) {
        setProblem(source.id, {});
    } else if (response.status == 403 || response.status == 429) {
        // Told to slow down: not even a refresh the user asks for goes back
        // before the source's interval has passed.
        m_store->setValue("blocked:" + source.id, QString::number(now + source.interval));
        setProblem(source.id, tr("%1: asked us to slow down").arg(source.name));
    } else if (response.status == 0) {
        setProblem(source.id, tr("%1: no answer (%2)").arg(source.name, response.error));
    } else {
        setProblem(source.id, tr("%1: answered with HTTP %2").arg(source.name).arg(response.status));
    }

    // An answer may arrive for a feed the user has since taken away.
    const bool gone = std::none_of(m_sources.cbegin(), m_sources.cend(),
                                   [&source](const Source &known) { return known.id == source.id; });
    if (gone || m_off.contains(source.id))
        setProblem(source.id, {});
    m_inFlight.remove(source.id);
    if (!kind.isEmpty())
        emit saved(kind);
    if (!busy())
        emit busyChanged();
}

void Fetcher::setProblem(const QString &id, const QString &problem) {
    if (m_problems.value(id) == problem)
        return;
    if (problem.isEmpty())
        m_problems.remove(id);
    else
        m_problems.insert(id, problem);
    emit problemsChanged();
}
