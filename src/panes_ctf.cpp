#include "panes.h"

#include <algorithm>

QList<Row> Panes::ctfs(const Store &store, const View &view) {
    const qint64 now = view.now;
    // Soonest first, and without the ones that are over.
    QList<Row> rows;
    QList<Item> events = store.items("ctf", 0, view.search);
    std::reverse(events.begin(), events.end());
    for (const Item &item : std::as_const(events)) {
        const qint64 finish = item.extra.value("finish").toInteger();
        if (finish <= now)
            continue;
        rows << Row{
            .key = item.id,
            .kind = "ctf",
            .title = item.title,
            .url = item.url,
            .t = item.time,
            .finish = finish,
            .format = item.extra.value("format").toString(),
            .weight = item.extra.value("weight").toDouble(),
            .onsite = item.extra.value("onsite").toBool(),
        };
    }
    return rows;
}
