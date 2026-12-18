#include "backend.h"

#include <QDateTime>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QVersionNumber>
#include <algorithm>

#include "detail.h"
#include "panes.h"
#include "parse.h"
#include "rows.h"

namespace {

const qint64 hour = 3600, day = 86400;

} // namespace

Backend::Backend(Store *store, Transport *transport, Clock clock, QObject *parent)
    : QObject(parent), m_store(store), m_transport(transport),
      m_clock(clock ? std::move(clock) : Clock([] { return QDateTime::currentSecsSinceEpoch(); })),
      m_fetcher(store, transport, m_clock), m_announcer(store, &m_fetcher), m_open([](const QUrl &url) { QDesktopServices::openUrl(url); }),
      m_copy([](const QString &text) { QGuiApplication::clipboard()->setText(text); }) {
    m_now = m_clock();
    m_topics = m_store->list("topics", {"linux", "network", "web"});
    m_words = m_store->list("words");
    m_ecosystems = m_store->list("ecosystems", Fetcher::defaultEcosystems());
    m_allSeverities = m_store->value("allSeverities") == "1";
    m_unreadOnly = m_store->value("unreadOnly") == "1";
    m_feeds = m_store->list("feeds");
    m_off = m_store->list("sourcesOff");
    m_fetcher.readSettings();

    connect(&m_fetcher, &Fetcher::saved, this, [this](const QString &kind) {
        if (kind == "release")
            emit releaseChanged();
        rebuild(kind == "oss" ? "news" : kind == "advisory" ? "vulns" : kind);
    });
    connect(&m_fetcher, &Fetcher::busyChanged, this, [this] {
        emit busyChanged();
        if (m_started && !busy())
            scheduleNextFetch();
    });
    connect(&m_fetcher, &Fetcher::problemsChanged, this, &Backend::problemsChanged);

    // Times in the window are relative ("3h ago"), so they need a clock; it
    // runs only while the window has the keyboard, and catches up when it
    // gets it back.
    m_minute.setInterval(60 * 1000);
    connect(&m_minute, &QTimer::timeout, this, [this] {
        m_now = m_clock();
        emit nowChanged();
    });
    // Not a poll: one timer, set for the moment the next source is due.
    m_due.setSingleShot(true);
    connect(&m_due, &QTimer::timeout, this, [this] {
        m_fetcher.fetchDue();
        scheduleNextFetch();
    });

    for (const char *pane : {"news", "vulns", "kev", "ctf", "intel"})
        rebuild(pane);
}

void Backend::start() {
    m_started = true;
    m_fetching = true;
    forgetOldScores();
    m_fetcher.fetchDue();
    scheduleNextFetch();
}

// A score is asked for again once it is a day old, and shown meanwhile. One
// that has not been asked for in a week is no longer kept.
void Backend::forgetOldScores() {
    const qint64 now = m_clock();
    for (const QString &key : m_store->keys("epss:")) {
        const qint64 at = QJsonDocument::fromJson(m_store->value(key).toUtf8()).object().value("at").toInteger();
        if (now - at > 7 * day)
            m_store->removeValue(key);
    }
}

void Backend::scheduleNextFetch() {
    // A source in flight is not counted, so this is never a busy loop.
    m_due.start(int(qMax<qint64>(5, m_fetcher.nextDueIn() + 1) * 1000));
}

void Backend::refresh() {
    m_now = m_clock();
    emit nowChanged();
    if (!m_lingering.isEmpty()) {
        m_lingering.clear();
        rebuildWatched();
    }
    m_fetching = true;
    m_fetcher.fetchDue(true);
    if (m_started)
        scheduleNextFetch();
}

void Backend::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    m_announcer.setWatching(active);
    if (active) {
        m_now = m_clock();
        emit nowChanged();
        m_minute.start();
    } else {
        m_minute.stop();
    }
    emit activeChanged();
}

RowModel *Backend::model(const QString &pane) {
    return pane == "news" ? &m_news : pane == "vulns" ? &m_vulns : pane == "kev" ? &m_kev : pane == "ctf" ? &m_ctf : nullptr;
}

const RowModel *Backend::model(const QString &pane) const {
    return const_cast<Backend *>(this)->model(pane);
}

QString Backend::cveAt(const QString &pane, int index) const {
    const RowModel *list = model(pane);
    const QVariantMap row = list ? list->get(index) : QVariantMap();
    // A row says which CVE it is about in one of these, most certain first.
    QString cve;
    for (const char *field : {"cve", "id", "title"}) {
        if (cve.isEmpty())
            cve = Rows::cveIn(row.value(field).toString());
    }
    return cve;
}

QString Backend::copyLink(const QString &pane, int index) {
    const RowModel *list = model(pane);
    const QString url = list ? list->get(index).value("url").toString() : QString();
    if (!Parse::isWebUrl(url))
        return {};
    m_copy(url);
    return url;
}

QString Backend::copyCve(const QString &pane, int index) {
    const QString cve = cveAt(pane, index);
    if (!cve.isEmpty())
        m_copy(cve);
    return cve;
}

QString Backend::copyDetailCve() {
    const QString cve = m_detail.value("cve").toString();
    if (!cve.isEmpty())
        m_copy(cve);
    return cve;
}

void Backend::toggleUnreadOnly() {
    m_unreadOnly = !m_unreadOnly;
    m_lingering.clear();
    m_store->setValue("unreadOnly", m_unreadOnly ? "1" : "0");
    emit filtersChanged();
    rebuildWatched();
}

// What the lists are built from, as it stands now.
Panes::View Backend::view() const {
    Panes::View view;
    view.now = m_clock();
    view.search = m_search;
    view.topics = m_topics;
    view.words = m_words;
    view.ecosystems = m_ecosystems;
    view.feeds = m_feeds;
    view.off = m_off;
    view.allSeverities = m_allSeverities;
    view.unreadOnly = m_unreadOnly;
    view.lingering = m_lingering;
    view.unfolded = m_unfolded;
    return view;
}

// A row the user has just dealt with keeps its place.
void Backend::linger(const QVariantMap &row) {
    if (m_unreadOnly)
        m_lingering.insert(row.value("key").toString());
}

void Backend::toggleNotify() {
    m_announcer.setEnabled(!m_announcer.enabled());
    emit filtersChanged();
}

void Backend::reload() {
    for (const char *pane : {"news", "vulns", "kev", "ctf", "intel"})
        rebuild(pane);
    emit releaseChanged();
}

QString Backend::newer() const {
    const QString latest = m_store->value("release:latest");
    const QVersionNumber running = QVersionNumber::fromString(QCoreApplication::applicationVersion());
    return !running.isNull() && QVersionNumber::fromString(latest) > running ? latest : QString();
}

void Backend::setPinned(bool pinned) {
    if (m_pinned == pinned)
        return;
    m_pinned = pinned;
    emit releaseChanged();
}

void Backend::openRelease() {
    m_open(QUrl("https://github.com/umibear/secops/releases/latest"));
}

void Backend::rebuild(const QString &pane) {
    if (pane == "news")
        rebuildNews();
    else if (pane == "vulns")
        rebuildVulns();
    else if (pane == "kev")
        rebuildKev();
    else if (pane == "ctf")
        rebuildCtf();
    else if (pane == "intel")
        rebuildIntel();
}

void Backend::rebuildNews() {
    const Panes::News built = Panes::news(*m_store, view());
    m_headlines = built.headlines;
    m_headlinesShown = built.shown;
    m_unreadNews = built.unread;
    m_watchedNews = built.watched;
    m_fresh = built.fresh;
    m_news.setRows(built.rows);
    emit statusChanged();
}

void Backend::rebuildVulns() {
    const Panes::Vulns built = Panes::vulns(*m_store, view());
    m_unreadVulns = built.unread;
    m_watchedVulns = built.watched;
    m_vulns.setRows(built.rows);
    emit statusChanged();
}

void Backend::rebuildKev() {
    const Panes::Kev built = Panes::kev(*m_store, view());
    m_unreadKev = built.unread;
    m_watchedKev = built.watched;
    m_kevWeek = built.week;
    m_kevTotal = built.total;
    m_kev.setRows(built.rows);
    emit statusChanged();
}

void Backend::rebuildCtf() {
    m_ctf.setRows(Panes::ctfs(*m_store, view()));
}

void Backend::rebuildIntel() {
    m_infocon = m_store->value("intel:infocon");
    m_portsDate = m_store->value("intel:portsDate");
    m_botnets = m_store->value("intel:c2", "-1").toInt();
    m_ports.clear();
    const QJsonArray ranks = QJsonDocument::fromJson(m_store->value("intel:ports").toUtf8()).array();
    qint64 most = 1;
    for (const QJsonValue &entry : ranks)
        most = qMax(most, entry.toObject().value("records").toInteger());
    for (const QJsonValue &entry : ranks) {
        const qint64 records = entry.toObject().value("records").toInteger();
        m_ports << QVariantMap{{"port", entry.toObject().value("port").toInt()},
                               {"records", records},
                               {"share", double(records) / double(most)}};
    }
    emit intelChanged();
}

void Backend::activate(const QString &pane, int index) {
    RowModel *list = model(pane);
    const QVariantMap row = list ? list->get(index) : QVariantMap();
    if (row.isEmpty())
        return;
    const QString key = row.value("key").toString();
    if (row.value("group").toBool()) {
        if (!m_unfolded.remove(key))
            m_unfolded.insert(key);
        rebuild(pane);
        return;
    }
    // An exploited CVE's own link is only its NVD page, which its details
    // list among everything else.
    if (pane != "kev" || !showDetail(pane, index))
        openInBrowser(pane, index);
}

void Backend::openInBrowser(const QString &pane, int index) {
    RowModel *list = model(pane);
    const QVariantMap row = list ? list->get(index) : QVariantMap();
    if (row.isEmpty())
        return;
    const QString url = row.value("url").toString();
    linger(row);
    m_store->setRead(row.value("ids").toStringList(), true);
    rebuild(pane);
    // The store only holds web links, and this is where one is acted on, so
    // it is checked here once more.
    if (Parse::isWebUrl(url))
        m_open(QUrl(url));
}

void Backend::toggleRead(const QString &pane, int index) {
    RowModel *list = model(pane);
    const QVariantMap row = list ? list->get(index) : QVariantMap();
    const QStringList ids = row.value("ids").toStringList();
    if (ids.isEmpty())
        return;
    linger(row);
    m_store->setRead(ids, !row.value("read").toBool());
    rebuild(pane);
}

void Backend::markAllRead(const QString &pane) {
    RowModel *list = model(pane);
    if (!list)
        return;
    QStringList ids;
    for (const QVariantMap &row : list->rows())
        ids << row.value("ids").toStringList();
    m_store->setRead(ids, true);
    rebuild(pane);
}

void Backend::markEverythingRead() {
    for (const char *pane : {"news", "vulns", "kev", "ctf"})
        markAllRead(pane);
}

void Backend::openSite(const QString &pane) {
    static const QHash<QString, QString> sites{
        {"news", "https://seclists.org/oss-sec/"},
        {"vulns", "https://github.com/advisories"},
        {"kev", "https://www.cisa.gov/known-exploited-vulnerabilities-catalog"},
        {"intel", "https://isc.sans.edu/"},
        {"ctf", "https://ctftime.org/event/list/upcoming"},
    };
    if (sites.contains(pane))
        m_open(QUrl(sites.value(pane)));
}

void Backend::setSearch(const QString &search) {
    const QString trimmed = search.trimmed();
    if (trimmed == m_search)
        return;
    m_search = trimmed;
    emit searchChanged();
    for (const char *pane : {"news", "vulns", "kev", "ctf"})
        rebuild(pane);
}

QStringList Backend::topicNames() const {
    return Panes::topics();
}

QVariantList Backend::ecosystemList() const {
    QVariantList list;
    for (const QString &ecosystem : Fetcher::allEcosystems())
        list << QVariantMap{{"eco", ecosystem}, {"label", Rows::ecosystemLabel(ecosystem)}, {"vendor", false}};
    for (const QString &vendor : Fetcher::vendors())
        list << QVariantMap{{"eco", vendor}, {"label", Rows::ecosystemLabel(vendor)}, {"vendor", true}};
    return list;
}

void Backend::toggleTopic(const QString &topic) {
    if (!Panes::topics().contains(topic))
        return;
    if (!m_topics.removeOne(topic))
        m_topics << topic;
    m_store->setList("topics", m_topics);
    emit filtersChanged();
    rebuildNews();
}

bool Backend::addWord(const QString &word) {
    static const QRegularExpression plain("^[a-z0-9 ._-]{1,40}$");
    const QString added = word.simplified().toLower();
    if (!plain.match(added).hasMatch() || m_words.contains(added))
        return false;
    m_words << added;
    m_store->setList("words", m_words);
    emit filtersChanged();
    rebuildWatched();
    return true;
}

void Backend::removeWord(const QString &word) {
    if (!m_words.removeOne(word))
        return;
    m_store->setList("words", m_words);
    emit filtersChanged();
    rebuildWatched();
}

// The watchlist marks rows in each of these.
void Backend::rebuildWatched() {
    rebuildNews();
    rebuildVulns();
    rebuildKev();
}

QVariantList Backend::sites() const {
    QVariantList list;
    for (const Fetcher::Feed &feed : Fetcher::builtIn())
        list << QVariantMap{{"id", feed.id}, {"name", feed.name}};
    return list;
}

QVariantList Backend::feeds() const {
    QVariantList list;
    for (const QString &address : m_feeds)
        list << QVariantMap{{"code", Fetcher::custom(address).code}, {"url", address}};
    return list;
}

void Backend::toggleSource(const QString &id) {
    const QList<Fetcher::Feed> known = Fetcher::builtIn();
    if (std::none_of(known.begin(), known.end(), [&id](const Fetcher::Feed &feed) { return feed.id == id; }))
        return;
    if (!m_off.removeOne(id))
        m_off << id;
    m_store->setList("sourcesOff", m_off);
    m_fetcher.setOff(m_off);
    emit filtersChanged();
    rebuildNews();
    // One turned back on may be long due.
    if (m_started)
        m_fetcher.fetchDue();
}

QString Backend::addFeed(const QString &address) {
    const QString trimmed = address.trimmed();
    const QUrl url(trimmed, QUrl::StrictMode);
    if (!Parse::isWebUrl(trimmed) || !url.isValid() || url.host().isEmpty() || trimmed.size() > 500)
        return tr("A feed's address starts with https:// or http://");
    if (!url.userInfo().isEmpty())
        return tr("An address with a password in it is not kept");
    if (m_feeds.contains(trimmed))
        return tr("That feed is already here");
    if (m_feeds.size() >= 20)
        return tr("Twenty feeds of your own is the most");
    m_feeds << trimmed;
    m_store->setList("feeds", m_feeds);
    m_fetcher.setFeeds(m_feeds);
    emit filtersChanged();
    rebuildNews();
    if (m_started)
        m_fetcher.fetchDue();
    return {};
}

void Backend::removeFeed(const QString &address) {
    if (!m_feeds.removeOne(address))
        return;
    m_store->setList("feeds", m_feeds);
    m_fetcher.setFeeds(m_feeds);
    emit filtersChanged();
    rebuildNews();
}

void Backend::toggleEcosystem(const QString &ecosystem) {
    if (!Fetcher::allEcosystems().contains(ecosystem) && !Fetcher::vendors().contains(ecosystem))
        return;
    if (!m_ecosystems.removeOne(ecosystem))
        m_ecosystems << ecosystem;
    m_store->setList("ecosystems", m_ecosystems);
    m_fetcher.setEcosystems(m_ecosystems);
    emit filtersChanged();
    rebuildVulns();
    // One just turned on has never been asked, so it is due now.
    if (m_started)
        m_fetcher.fetchDue();
}

void Backend::toggleAllSeverities() {
    m_allSeverities = !m_allSeverities;
    m_store->setValue("allSeverities", m_allSeverities ? "1" : "0");
    emit filtersChanged();
    rebuildVulns();
}

bool Backend::showDetail(const QString &pane, int index) {
    RowModel *list = model(pane);
    const QVariantMap row = list ? list->get(index) : QVariantMap();
    const QString cve = cveAt(pane, index);
    if (cve.isEmpty())
        return false;
    // A row that is one thing has been looked at; one that holds several has not.
    if (!row.value("group").toBool()) {
        linger(row);
        m_store->setRead(row.value("ids").toStringList(), true);
        rebuild(pane);
    }
    buildDetail(cve);
    return true;
}

void Backend::closeDetail() {
    if (m_detail.isEmpty())
        return;
    m_detail.clear();
    emit detailChanged();
}

void Backend::openDetailLink(int index) {
    const QVariantList links = m_detail.value("links").toList();
    if (index < 0 || index >= links.size())
        return;
    const QString url = links.at(index).toMap().value("url").toString();
    if (Parse::isWebUrl(url))
        m_open(QUrl(url));
}

void Backend::buildDetail(const QString &cve) {
    QVariantMap detail = Detail::build(*m_store, cve);

    // A score is FIRST's for a day; an older one is shown while a new one is asked for.
    const QJsonObject kept = QJsonDocument::fromJson(m_store->value("epss:" + cve).toUtf8()).object();
    const bool fresh = !kept.isEmpty() && m_clock() - kept.value("at").toInteger() < day;
    QVariantMap epss = kept.toVariantMap();
    epss.insert("state", kept.isEmpty() ? "none" : kept.contains("score") ? "known" : "unknown");
    // FIRST is a source like the others: told to slow down, it is left alone.
    const bool blocked = m_store->value("blocked:epss").toLongLong() > m_clock();
    const bool ask = !fresh && m_fetching && !blocked;
    if (ask && kept.isEmpty())
        epss.insert("state", "asking");
    else if (blocked && kept.isEmpty())
        epss.insert("state", "waiting");
    detail.insert("epss", epss);

    // Shown before FIRST is asked: its answer is written into what is shown.
    m_detail = detail;
    emit detailChanged();
    if (ask)
        askEpss(cve);
}

void Backend::askEpss(const QString &cve) {
    // One that is being asked for is not asked for again.
    if (m_epssAsking.contains(cve))
        return;
    m_epssAsking.insert(cve);
    Request request;
    request.url = QUrl("https://api.first.org/data/v1/epss");
    request.url.setQuery(QUrlQuery{{"cve", cve}});
    request.timeoutMs = 15000;
    // The answer may come after the window has gone.
    m_transport->get(request, [self = QPointer<Backend>(this), cve](const Response &response) {
        if (!self)
            return;
        self->m_epssAsking.remove(cve);
        const bool slowDown = response.status == 403 || response.status == 429;
        if (slowDown)
            self->m_store->setValue("blocked:epss", QString::number(self->m_clock() + hour));
        const auto score = response.status == 200 ? Parse::epss(response.body, cve) : std::nullopt;
        QVariantMap epss;
        if (score) {
            QJsonObject kept = *score;
            kept.insert("at", self->m_clock());
            self->m_store->setValue("epss:" + cve, QString::fromUtf8(QJsonDocument(kept).toJson(QJsonDocument::Compact)));
            epss = kept.toVariantMap();
            epss.insert("state", kept.contains("score") ? "known" : "unknown");
        } else {
            // What was known before still is; with nothing known, say it failed.
            epss = self->m_detail.value("epss").toMap();
            if (epss.value("state") == "asking")
                epss.insert("state", slowDown ? "waiting" : "failed");
        }
        if (self->m_detail.value("cve") != cve)
            return;
        self->m_detail.insert("epss", epss);
        emit self->detailChanged();
    });
}
