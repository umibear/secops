#include "panes.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>

#include "fetcher.h"
#include "rows.h"
#include "watch.h"

using namespace Rows;

namespace {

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

} // namespace

const QStringList &Panes::topics() {
    static const QStringList order{"linux", "network", "web", "cloud"};
    return order;
}

// Whether a row is read and the lists are leaving those out.
bool Panes::leftOut(const View &view, const QVariantMap &row, const QList<QVariantMap> &children) {
    if (!view.unreadOnly || !view.search.isEmpty() || !row.value("read").toBool())
        return false;
    if (view.lingering.contains(row.value("key").toString()))
        return false;
    return std::none_of(children.begin(), children.end(),
                        [&view](const QVariantMap &child) { return view.lingering.contains(child.value("key").toString()); });
}

Panes::News Panes::news(const Store &store, const View &view) {
    static const QRegularExpression reply("^(?:(?:Re|RE|Fwd|FW|Fw)\\s*:\\s*)*(.*)$",
                                          QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression leadingCve("^(CVE-\\d+-\\d+):");
    static const QRegularExpression projectOf("^(?:CVE-\\d+-\\d+:\\s*)?(?:\\[[^\\]]*\\]\\s*)*([^:\\[]{2,40}):\\s");
    static const QRegularExpression restOf("^(?:CVE-\\d+-\\d+:\\s*)?(?:[^:]{2,40}:\\s*)?(.*)$",
                                           QRegularExpression::DotMatchesEverythingOption);
    const qint64 now = view.now;
    const bool searching = !view.search.isEmpty();
    QList<Entry> entries;

    // Headlines are kept for a month; the ones shown are those of the sites
    // turned on and of the user's own feeds.
    QSet<QString> shown, own;
    for (const Fetcher::Feed &feed : Fetcher::builtIn())
        if (!view.off.contains(feed.id))
            shown << feed.code;
    for (const QString &address : std::as_const(view.feeds))
        own << Fetcher::custom(address).code;

    for (const Item &item : store.items("news", now - 7 * day, view.search)) {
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
    for (const Item &item : store.items("oss", now - 4 * day, view.search)) {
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
            {"open", several && view.unfolded.contains(key)},
            {"child", false},
        };
        entry.text = texts.join(' ');
        entries << entry;
    }
    News built;
    built.headlines = entries.size();

    // What names something on the watchlist is marked, a folded row for any
    // of the threads in it.
    const QRegularExpression watching = Watch::pattern(view.words);
    for (Entry &entry : entries) {
        entry.row.insert("watched", watching.match(entry.text).hasMatch());
        for (QVariantMap &child : entry.children)
            child.insert("watched", watching.match(child.value("title").toString()).hasMatch());
    }

    // The topics and the user's own words pick the headlines; the mailing
    // list and the user's own feeds always show, and a search looks at
    // everything.
    QStringList words = view.words;
    for (const QString &topic : std::as_const(view.topics))
        words << topicWords().value(topic);
    if (!searching && !words.isEmpty()) {
        const QRegularExpression wanted = Watch::pattern(words);
        entries.removeIf([&](const Entry &entry) {
            return entry.row.value("kind") != "oss" && !entry.row.value("own").toBool()
                   && !wanted.match(entry.text).hasMatch();
        });
    }

    entries.removeIf([&view](const Entry &entry) { return leftOut(view, entry.row, entry.children); });

    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.row.value("t").toLongLong() > b.row.value("t").toLongLong();
    });
    if (entries.size() > most)
        entries.resize(most);

    built.shown = entries.size();
    built.unread = unread(entries);
    built.watched = watchedUnread(entries);
    built.fresh = std::count_if(entries.begin(), entries.end(), [now](const Entry &entry) {
        return !entry.row.value("read").toBool() && entry.row.value("t").toLongLong() > now - day;
    });
    built.rows = flatten(entries);
    return built;
}
