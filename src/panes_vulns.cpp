#include "panes.h"

#include <QHash>
#include <QRegularExpression>

#include "fetcher.h"
#include "rows.h"
#include "watch.h"

using namespace Rows;

Panes::Vulns Panes::vulns(const Store &store, const View &view) {
    const qint64 now = view.now;
    const bool searching = !view.search.isEmpty();
    // One row per package: its worst severity, how many advisories, the newest first.
    QStringList order;
    QHash<QString, QList<Item>> packages;
    for (const Item &item : store.items("advisory", now - 90 * day, view.search)) {
        const QString severity = item.extra.value("sev").toString();
        if (!view.ecosystems.contains(item.source))
            continue;
        if (!view.allSeverities && !searching && rank(severity) < 3)
            continue;
        // A package's advisories are one row; a vendor's are a row each.
        const QString package = item.extra.value("pkg").toString();
        const QString key = "adv:" + item.source + ":" + (package.isEmpty() ? item.id : package);
        if (!packages.contains(key))
            order << key;
        packages[key] << item;
    }

    const QRegularExpression watching = Watch::pattern(view.words);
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
            if (!leftOut(view, entry.row))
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
            {"open", several && view.unfolded.contains(key)},
            {"child", false},
            {"watched", watched},
        };
        if (!leftOut(view, entry.row, entry.children))
            entries << entry;
    }
    if (entries.size() > most)
        entries.resize(most);
    Vulns built;
    built.unread = unread(entries);
    built.watched = watchedUnread(entries);
    built.rows = flatten(entries);
    return built;
}
