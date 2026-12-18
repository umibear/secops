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
        const Row row{
            .key = item.id,
            .kind = "kev",
            .title = item.title,
            .url = item.url,
            .t = item.time,
            .read = item.read,
            .watched = watched,
            .ids = {item.id},
            .cve = item.extra.value("cve").toString(),
            .vendor = vendor,
            .product = product,
            .flaw = flaw,
            .due = item.extra.value("due").toString(),
            .ransom = item.extra.value("ransom").toBool(),
        };
        if (!leftOut(view, row))
            built.rows << row;
    }
    built.week = store.count("kev", now - 7 * day);
    built.total = store.count("kev");
    return built;
}
