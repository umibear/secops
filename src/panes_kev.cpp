#include "panes.h"

#include <QRegularExpression>

#include "rows.h"
#include "watch.h"

using namespace Rows;

Panes::Kev Panes::kev(const Store &store, const View &view) {
    const qint64 now = view.now;
    // The catalog goes back to 2021; the list is its last three months, and
    // a search reaches all of it.
    const QRegularExpression watching = Watch::pattern(view.words);
    Kev built;
    for (const Item &item : store.items("kev", now - 90 * day, view.search)) {
        if (built.rows.size() == most)
            break;
        built.unread += item.read ? 0 : 1;
        // CISA's name for a flaw mostly starts with the vendor and product
        // the row already shows on the line above.
        const QString vendor = item.extra.value("vendor").toString();
        const QString product = item.extra.value("product").toString();
        QString flaw = item.title;
        if (flaw.startsWith(vendor + ' ' + product + ' ', Qt::CaseInsensitive))
            flaw = flaw.mid(vendor.size() + product.size() + 2);
        const bool watched = watching.match(vendor + ' ' + product + ' ' + item.title).hasMatch();
        built.watched += watched && !item.read ? 1 : 0;
        if (leftOut(view, {{"key", item.id}, {"read", item.read}}))
            continue;
        built.rows << QVariantMap{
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
    built.week = store.count("kev", now - 7 * day);
    built.total = store.count("kev");
    return built;
}
