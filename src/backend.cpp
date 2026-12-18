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
#include <QTimeZone>
#include <QUrlQuery>
#include <QVersionNumber>
#include <algorithm>

#include "parse.h"

namespace {

const qint64 hour = 3600, day = 86400;
// The most rows a list is given; past this nobody is reading any more.
const int mostRows = 300;

const QStringList &topicOrder() {
    static const QStringList order{"linux", "network", "web", "cloud"};
    return order;
}

// A headline is on a topic when it has one of the topic's words.
const QHash<QString, QStringList> &topicWords() {
    static const QHash<QString, QStringList> words{
        {"linux",
         {"linux", "kernel", "ubuntu", "debian", "arch linux", "fedora", "red hat", "rhel", "glibc", "systemd",
          "sudo", "openssh", "ssh", "polkit", "xz", "gnu", "open source"}},
        {"network",
         {"router", "routers", "firewall", "vpn", "cisco", "fortinet", "fortigate", "fortios", "palo alto",
          "pan-os", "juniper", "ivanti", "sonicwall", "citrix", "netscaler", "f5", "big-ip", "mikrotik", "dns",
          "bgp", "network", "zyxel", "tp-link", "d-link", "netgear", "ubiquiti", "openvpn", "wireguard", "ddos",
          "botnet"}},
        {"web",
         {"php", "node", "node.js", "nodejs", "npm", "pypi", "python", "nginx", "apache", "tomcat", "wordpress",
          "plugin", "drupal", "laravel", "javascript", "typescript", "react", "next.js", "django", "rails", "ruby",
          "go module", "rust", "java", "spring", "log4j", "xss", "sql injection", "sqli", "rce", "deserialization",
          "supply chain", "solr", "struts", "jenkins", "gitlab", "github"}},
        {"cloud",
         {"aws", "azure", "gcp", "google cloud", "kubernetes", "k8s", "docker", "container", "cloud", "s3",
          "terraform", "vmware", "esxi", "vcenter"}},
    };
    return words;
}

// Which of the theme's colors a source's name is written in.
QString tint(const QString &source) {
    static const QHash<QString, QString> tints{
        {"THN", "red"}, {"KREBS", "yellow"}, {"DARKREAD", "magenta"}, {"RECORD", "cyan"}, {"SECAFF", "green"},
    };
    return tints.value(source, "foreground");
}

QString ecosystemLabel(const QString &ecosystem) {
    static const QHash<QString, QString> labels{
        {"composer", "PHP"}, {"npm", "NODE"}, {"pip", "PYTHON"}, {"go", "GO"}, {"rust", "RUST"}, {"maven", "JAVA"},
        {"paloalto", "PALO ALTO"},
    };
    return labels.value(ecosystem, ecosystem.toUpper());
}

// Severity as a number to sort and color by: critical 4 down to low 1, and
// 0 for none stated. Mailing lists say "important" and "moderate".
int rank(const QString &severity) {
    if (severity == "critical")
        return 4;
    if (severity == "high" || severity == "important")
        return 3;
    if (severity == "medium" || severity == "moderate")
        return 2;
    return severity == "low" ? 1 : 0;
}

// One row and, when it holds several things and is unfolded, theirs.
struct Entry {
    QVariantMap row;
    QList<QVariantMap> children;
    QString text; // what a topic's words are looked for in
};

QList<QVariantMap> flatten(const QList<Entry> &entries) {
    QList<QVariantMap> rows;
    for (const Entry &entry : entries) {
        rows << entry.row;
        if (entry.row.value("open").toBool())
            rows << entry.children;
    }
    return rows;
}

// The first CVE a text names, in capitals, or nothing.
QString cveIn(const QString &text) {
    static const QRegularExpression cve("\\bCVE-[0-9]{4}-[0-9]{4,}\\b", QRegularExpression::CaseInsensitiveOption);
    return cve.match(text).captured(0).toUpper();
}

// Whether a text names this CVE, and not a longer one that starts the same.
bool names(const QString &text, const QString &cve) {
    static const QRegularExpression any("\\bCVE-[0-9]{4}-[0-9]{4,}\\b", QRegularExpression::CaseInsensitiveOption);
    auto matches = any.globalMatch(text);
    while (matches.hasNext()) {
        if (matches.next().captured(0).compare(cve, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

// Unread rows that are on the watchlist.
int watchedUnread(const QList<Entry> &entries) {
    return std::count_if(entries.begin(), entries.end(), [](const Entry &e) {
        return e.row.value("watched").toBool() && !e.row.value("read").toBool();
    });
}

int unread(const QList<Entry> &entries) {
    return std::count_if(entries.begin(), entries.end(), [](const Entry &e) { return !e.row.value("read").toBool(); });
}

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
            cve = cveIn(row.value(field).toString());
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

// Whether a row is read and the lists are leaving those out.
bool Backend::leftOut(const QVariantMap &row, const QList<QVariantMap> &children) const {
    if (!m_unreadOnly || !m_search.isEmpty() || !row.value("read").toBool())
        return false;
    if (m_lingering.contains(row.value("key").toString()))
        return false;
    return std::none_of(children.begin(), children.end(),
                        [this](const QVariantMap &child) { return m_lingering.contains(child.value("key").toString()); });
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
    static const QRegularExpression reply("^(?:(?:Re|RE|Fwd|FW|Fw)\\s*:\\s*)*(.*)$",
                                          QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression leadingCve("^(CVE-\\d+-\\d+):");
    static const QRegularExpression projectOf("^(?:CVE-\\d+-\\d+:\\s*)?(?:\\[[^\\]]*\\]\\s*)*([^:\\[]{2,40}):\\s");
    static const QRegularExpression restOf("^(?:CVE-\\d+-\\d+:\\s*)?(?:[^:]{2,40}:\\s*)?(.*)$",
                                           QRegularExpression::DotMatchesEverythingOption);
    const qint64 now = m_clock();
    const bool searching = !m_search.isEmpty();
    QList<Entry> entries;

    // Headlines are kept for a month; the ones shown are those of the sites
    // turned on and of the user's own feeds.
    QSet<QString> shown, own;
    for (const Fetcher::Feed &feed : Fetcher::builtIn())
        if (!m_off.contains(feed.id))
            shown << feed.code;
    for (const QString &address : std::as_const(m_feeds))
        own << Fetcher::custom(address).code;

    for (const Item &item : m_store->items("news", now - 7 * day, m_search)) {
        if (!shown.contains(item.source) && !own.contains(item.source))
            continue;
        Entry entry;
        entry.row = {
            {"key", item.id},      {"kind", "news"},      {"src", item.source},
            {"tint", tint(item.source)}, {"title", item.title}, {"url", item.url},
            {"t", item.time},      {"read", item.read},   {"ids", QStringList{item.id}},
            {"group", false},      {"open", false},       {"child", false},
            {"own", own.contains(item.source)},
        };
        entry.text = item.title.toLower();
        entries << entry;
    }

    // oss-security: a thread and its replies are one row, and so are the
    // threads of one project, which announces its CVEs a post each.
    struct Post {
        Item item;
        QString thread, project, cve;
        int rank = 0;
    };
    QStringList projectOrder;
    QHash<QString, QList<Post>> projects;
    for (const Item &item : m_store->items("oss", now - 4 * day, m_search)) {
        if (!shown.contains("OSS-SEC"))
            break;
        Post post;
        post.item = item;
        post.thread = reply.match(item.title).captured(1).trimmed();
        if (post.thread.isEmpty())
            post.thread = item.title;
        post.rank = rank(item.extra.value("sev").toString());
        post.cve = leadingCve.match(post.thread).captured(1);
        post.project = projectOf.match(post.thread).captured(1).trimmed();
        const QString key = (post.project.isEmpty() ? post.thread : post.project).toLower();
        if (!projects.contains(key))
            projectOrder << key;
        projects[key] << post;
    }
    for (const QString &projectKey : std::as_const(projectOrder)) {
        const QList<Post> &posts = projects[projectKey]; // newest first
        QStringList threadOrder;
        QHash<QString, QList<Post>> threads;
        for (const Post &post : posts) {
            if (!threads.contains(post.thread))
                threadOrder << post.thread;
            threads[post.thread] << post;
        }
        const Post &worst = *std::max_element(posts.begin(), posts.end(),
                                              [](const Post &a, const Post &b) { return a.rank < b.rank; });
        QSet<QString> cves;
        for (const Post &post : posts)
            if (!post.cve.isEmpty())
                cves << post.cve;

        // A thread is as read as its newest post, so a reply brings it back.
        Entry entry;
        const QString key = "oss:" + projectKey;
        QStringList ids, texts;
        int unreadThreads = 0;
        for (const QString &thread : std::as_const(threadOrder)) {
            const Post &newest = threads[thread].first();
            ids << newest.item.id;
            texts << thread.toLower();
            unreadThreads += newest.item.read ? 0 : 1;
            entry.children << QVariantMap{
                {"key", newest.item.id}, {"kind", "oss"},           {"child", true},
                {"group", false},        {"open", false},           {"title", thread},
                {"url", newest.item.url}, {"t", newest.item.time},  {"read", newest.item.read},
                {"sev", newest.item.extra.value("sev").toString()}, {"rank", newest.rank},
                {"replies", int(threads[thread].size()) - 1},       {"ids", QStringList{newest.item.id}},
            };
        }
        const bool several = threadOrder.size() > 1;
        const QString first = threadOrder.first();
        entry.row = {
            {"key", key},
            {"kind", "oss"},
            {"src", "OSS-SEC"},
            {"tint", "blue"},
            {"title", first},
            {"project", posts.first().project},
            {"rest", restOf.match(first).captured(1)},
            {"cves", int(cves.size())},
            {"count", int(threadOrder.size())},
            {"replies", int(posts.size() - threadOrder.size())},
            {"url", posts.first().item.url},
            {"t", posts.first().item.time},
            {"sev", worst.item.extra.value("sev").toString()},
            {"score", worst.item.extra.value("score").toString()},
            {"rank", worst.rank},
            {"ids", ids},
            {"unread", unreadThreads},
            {"read", unreadThreads == 0},
            {"group", several},
            {"open", several && m_unfolded.contains(key)},
            {"child", false},
        };
        entry.text = texts.join(' ');
        entries << entry;
    }
    m_headlines = entries.size();

    // What names something on the watchlist is marked, a folded row for any
    // of the threads in it.
    const QRegularExpression watching = watchlist();
    for (Entry &entry : entries) {
        entry.row.insert("watched", watching.match(entry.text).hasMatch());
        for (QVariantMap &child : entry.children)
            child.insert("watched", watching.match(child.value("title").toString()).hasMatch());
    }

    // The topics and the user's own words pick the headlines; the mailing
    // list and the user's own feeds always show, and a search looks at
    // everything.
    QStringList words = m_words;
    for (const QString &topic : std::as_const(m_topics))
        words << topicWords().value(topic);
    if (!searching && !words.isEmpty()) {
        const QRegularExpression wanted = Watch::pattern(words);
        entries.removeIf([&](const Entry &entry) {
            return entry.row.value("kind") != "oss" && !entry.row.value("own").toBool()
                   && !wanted.match(entry.text).hasMatch();
        });
    }

    entries.removeIf([this](const Entry &entry) { return leftOut(entry.row, entry.children); });

    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.row.value("t").toLongLong() > b.row.value("t").toLongLong();
    });
    if (entries.size() > mostRows)
        entries.resize(mostRows);

    m_headlinesShown = entries.size();
    m_unreadNews = unread(entries);
    m_watchedNews = watchedUnread(entries);
    m_fresh = std::count_if(entries.begin(), entries.end(), [now](const Entry &entry) {
        return !entry.row.value("read").toBool() && entry.row.value("t").toLongLong() > now - day;
    });
    m_news.setRows(flatten(entries));
    emit statusChanged();
}

void Backend::rebuildVulns() {
    const qint64 now = m_clock();
    const bool searching = !m_search.isEmpty();
    // One row per package: its worst severity, how many advisories, the newest first.
    QStringList order;
    QHash<QString, QList<Item>> packages;
    for (const Item &item : m_store->items("advisory", now - 90 * day, m_search)) {
        const QString severity = item.extra.value("sev").toString();
        if (!m_ecosystems.contains(item.source))
            continue;
        if (!m_allSeverities && !searching && rank(severity) < 3)
            continue;
        // A package's advisories are one row; a vendor's are a row each.
        const QString package = item.extra.value("pkg").toString();
        const QString key = "adv:" + item.source + ":" + (package.isEmpty() ? item.id : package);
        if (!packages.contains(key))
            order << key;
        packages[key] << item;
    }

    const QRegularExpression watching = watchlist();
    QList<Entry> entries;
    for (const QString &key : std::as_const(order)) {
        const QList<Item> &items = packages[key];
        const Item &newest = items.first();
        Entry entry;
        QStringList ids;
        int worst = 0, unfixed = 0, unreadItems = 0;
        QString worstSeverity;
        const QString package = newest.extra.value("pkg").toString();
        bool watched = watching.match(package).hasMatch();
        for (const Item &item : items) {
            const QString severity = item.extra.value("sev").toString();
            const QString cve = item.extra.value("cve").toString();
            const QString fixed = item.extra.value("fixed").toString();
            ids << item.id;
            unfixed += fixed.isEmpty() ? 1 : 0;
            unreadItems += item.read ? 0 : 1;
            if (rank(severity) > worst || worstSeverity.isEmpty()) {
                worst = rank(severity);
                worstSeverity = severity;
            }
            entry.children << QVariantMap{
                {"key", item.id},  {"kind", "advisory"}, {"child", true},        {"group", false},
                {"open", false},   {"title", item.title}, {"url", item.url},     {"t", item.time},
                {"read", item.read}, {"sev", severity},  {"rank", rank(severity)}, {"id", cve.isEmpty() ? item.id : cve},
                {"fixed", fixed},  {"ids", QStringList{item.id}},
                {"watched", watching.match(package + ' ' + item.title).hasMatch()},
            };
            watched = watched || watching.match(item.title).hasMatch();
        }
        const bool several = items.size() > 1;
        const QString cve = newest.extra.value("cve").toString();
        if (Fetcher::vendors().contains(newest.source)) {
            // A vendor's advisory goes by the vendor's own name for it, and
            // says under its title which CVEs it is about and whose it is.
            const QString name = newest.extra.value("name").toString();
            const QStringList cves = newest.extra.value("cves").toString().split(' ', Qt::SkipEmptyParts);
            QString about = cves.value(0);
            if (cves.size() > 1)
                about += " +" + QString::number(cves.size() - 1);
            entry.row = {
                {"key", key},        {"kind", "advisory"},   {"vendor", true},
                {"eco", ecosystemLabel(newest.source)},      {"pkg", name},
                {"by", Fetcher::vendorName(newest.source)},  {"title", newest.title},
                {"url", newest.url}, {"t", newest.time},     {"sev", worstSeverity},
                {"rank", worst},     {"cve", cve},           {"id", about == name ? QString() : about},
                {"fixed", QString()}, {"count", 1},          {"unfixed", 0},
                {"ids", ids},        {"unread", unreadItems}, {"read", unreadItems == 0},
                {"group", false},    {"open", false},        {"child", false},
                {"watched", watched || watching.match(Fetcher::vendorName(newest.source)).hasMatch()},
            };
            entry.children.clear();
            if (!leftOut(entry.row))
                entries << entry;
            continue;
        }
        entry.row = {
            {"key", key},
            {"kind", "advisory"},
            {"eco", ecosystemLabel(newest.source)},
            {"pkg", newest.extra.value("pkg").toString()},
            {"title", newest.title},
            {"url", newest.url},
            {"t", newest.time},
            {"sev", worstSeverity},
            {"rank", worst},
            {"id", cve.isEmpty() ? newest.id : cve},
            {"fixed", newest.extra.value("fixed").toString()},
            {"count", int(items.size())},
            {"unfixed", unfixed},
            {"ids", ids},
            {"unread", unreadItems},
            {"read", unreadItems == 0},
            {"group", several},
            {"open", several && m_unfolded.contains(key)},
            {"child", false},
            {"watched", watched},
        };
        if (!leftOut(entry.row, entry.children))
            entries << entry;
    }
    if (entries.size() > mostRows)
        entries.resize(mostRows);
    m_unreadVulns = unread(entries);
    m_watchedVulns = watchedUnread(entries);
    m_vulns.setRows(flatten(entries));
    emit statusChanged();
}

void Backend::rebuildKev() {
    const qint64 now = m_clock();
    // The catalog goes back to 2021; the list is its last three months, and
    // a search reaches all of it.
    const QRegularExpression watching = watchlist();
    QList<QVariantMap> rows;
    int unreadRows = 0, watchedRows = 0;
    for (const Item &item : m_store->items("kev", now - 90 * day, m_search)) {
        if (rows.size() == mostRows)
            break;
        unreadRows += item.read ? 0 : 1;
        // CISA's name for a flaw mostly starts with the vendor and product
        // the row already shows on the line above.
        const QString vendor = item.extra.value("vendor").toString();
        const QString product = item.extra.value("product").toString();
        QString flaw = item.title;
        if (flaw.startsWith(vendor + ' ' + product + ' ', Qt::CaseInsensitive))
            flaw = flaw.mid(vendor.size() + product.size() + 2);
        const bool watched = watching.match(vendor + ' ' + product + ' ' + item.title).hasMatch();
        watchedRows += watched && !item.read ? 1 : 0;
        if (leftOut({{"key", item.id}, {"read", item.read}}))
            continue;
        rows << QVariantMap{
            {"key", item.id},
            {"kind", "kev"},
            {"cve", item.extra.value("cve").toString()},
            {"vendor", vendor},
            {"product", product},
            {"title", item.title},
            {"flaw", flaw},
            {"url", item.url},
            {"t", item.time},
            {"due", item.extra.value("due").toString()},
            {"ransom", item.extra.value("ransom").toBool()},
            {"watched", watched},
            {"read", item.read},
            {"ids", QStringList{item.id}},
            {"group", false},
            {"open", false},
            {"child", false},
        };
    }
    m_unreadKev = unreadRows;
    m_watchedKev = watchedRows;
    m_kevWeek = m_store->count("kev", now - 7 * day);
    m_kevTotal = m_store->count("kev");
    m_kev.setRows(rows);
    emit statusChanged();
}

void Backend::rebuildCtf() {
    const qint64 now = m_clock();
    // Soonest first, and without the ones that are over.
    QList<QVariantMap> rows;
    QList<Item> events = m_store->items("ctf", 0, m_search);
    std::reverse(events.begin(), events.end());
    for (const Item &item : std::as_const(events)) {
        const qint64 finish = item.extra.value("finish").toInteger();
        if (finish <= now)
            continue;
        rows << QVariantMap{
            {"key", item.id},
            {"kind", "ctf"},
            {"title", item.title},
            {"url", item.url},
            {"t", item.time},
            {"finish", finish},
            {"format", item.extra.value("format").toString()},
            {"weight", item.extra.value("weight").toDouble()},
            {"onsite", item.extra.value("onsite").toBool()},
            {"read", false},
            {"ids", QStringList()},
            {"group", false},
            {"open", false},
            {"child", false},
        };
    }
    m_ctf.setRows(rows);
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
    return topicOrder();
}

QVariantList Backend::ecosystemList() const {
    QVariantList list;
    for (const QString &ecosystem : Fetcher::allEcosystems())
        list << QVariantMap{{"eco", ecosystem}, {"label", ecosystemLabel(ecosystem)}, {"vendor", false}};
    for (const QString &vendor : Fetcher::vendors())
        list << QVariantMap{{"eco", vendor}, {"label", ecosystemLabel(vendor)}, {"vendor", true}};
    return list;
}

void Backend::toggleTopic(const QString &topic) {
    if (!topicOrder().contains(topic))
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
    QVariantMap detail{{"cve", cve}};
    // Everything the details can open, the NVD's page first. The window
    // writes the words for that one, since they are not anyone's title.
    QVariantList links{QVariantMap{{"kind", "nvd"}, {"url", "https://nvd.nist.gov/vuln/detail/" + cve}}};

    // The store finds candidates by text; each is then checked for this very CVE.
    for (const Item &item : m_store->items("kev", 0, cve)) {
        if (item.extra.value("cve").toString().compare(cve, Qt::CaseInsensitive) != 0)
            continue;
        detail.insert("kev", QVariantMap{
                                 {"vendor", item.extra.value("vendor").toString()},
                                 {"product", item.extra.value("product").toString()},
                                 {"title", item.title},
                                 {"about", item.extra.value("about").toString()},
                                 {"action", item.extra.value("action").toString()},
                                 {"added", QDateTime::fromSecsSinceEpoch(item.time, QTimeZone::UTC).date().toString(Qt::ISODate)},
                                 {"due", item.extra.value("due").toString()},
                                 {"ransom", item.extra.value("ransom").toBool()},
                             });
        break;
    }
    for (const Item &item : m_store->items("advisory", 0, cve)) {
        // A vendor's advisory may be about several CVEs.
        if (item.extra.value("cve").toString().compare(cve, Qt::CaseInsensitive) != 0
            && !names(item.extra.value("cves").toString(), cve))
            continue;
        const QString severity = item.extra.value("sev").toString();
        const bool vendor = Fetcher::vendors().contains(item.source);
        links << QVariantMap{
            {"kind", "advisory"},
            {"vendor", vendor},
            {"source", ecosystemLabel(item.source)},
            {"pkg", vendor ? item.extra.value("name").toString() : item.extra.value("pkg").toString()},
            {"title", item.title},
            {"sev", severity},
            {"rank", rank(severity)},
            {"fixed", item.extra.value("fixed").toString()},
            {"url", item.url},
            {"t", item.time},
        };
    }
    QList<Item> mentions;
    for (const char *kind : {"news", "oss"}) {
        for (const Item &item : m_store->items(kind, 0, cve)) {
            if (names(item.title, cve))
                mentions << item;
        }
    }
    std::stable_sort(mentions.begin(), mentions.end(), [](const Item &a, const Item &b) { return a.time > b.time; });
    for (const Item &item : std::as_const(mentions)) {
        links << QVariantMap{
            {"kind", item.kind},   {"source", item.source}, {"tint", tint(item.source)},
            {"title", item.title}, {"url", item.url},       {"t", item.time},
        };
    }
    detail.insert("links", links);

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
