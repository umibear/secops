#include "announcer.h"

#include "watch.h"

namespace {

// How many things a notice names before it says how many more there are.
const int mostLines = 4;

QStringList shortened(QStringList lines, const QString &more) {
    if (lines.size() <= mostLines)
        return lines;
    lines.resize(mostLines);
    lines << more;
    return lines;
}

} // namespace

Announcer::Announcer(Store *store, Fetcher *fetcher, QObject *parent)
    : QObject(parent), m_store(store), m_fetcher(fetcher) {
    connect(fetcher, &Fetcher::arrived, this, &Announcer::arrived);
    // A fetch asks many sources; the notices wait until all have answered.
    connect(fetcher, &Fetcher::busyChanged, this, [this] {
        if (!m_fetcher->busy())
            announce();
    });
}

bool Announcer::enabled() const {
    return m_store->value("notify", "1") == "1";
}

void Announcer::setEnabled(bool enabled) {
    m_store->setValue("notify", enabled ? "1" : "0");
}

void Announcer::setWatching(bool watching) {
    m_watching = watching;
    if (watching)
        m_arrived.clear();
}

void Announcer::arrived(const QList<Item> &items) {
    if (!m_watching)
        m_arrived << items;
}

void Announcer::announce() {
    const QList<Item> items = m_arrived;
    m_arrived.clear();
    if (!m_notices || !enabled() || items.isEmpty())
        return;

    const QRegularExpression watching = Watch::pattern(m_store->list("words"));
    QStringList exploited, watched;
    for (const Item &item : items) {
        const bool onList = watching.match(Watch::text(item)).hasMatch();
        if (item.kind == "kev") {
            const QString what = (item.extra.value("vendor").toString() + ' ' + item.extra.value("product").toString()).simplified();
            exploited << (item.extra.value("cve").toString() + (what.isEmpty() ? QString() : " · " + what));
        } else if (onList && (item.kind == "news" || item.kind == "oss" || item.kind == "advisory")) {
            const QString package = item.extra.value("pkg").toString();
            watched << (package.isEmpty() ? item.title : package + " · " + item.title);
        }
    }
    if (!exploited.isEmpty()) {
        const int more = exploited.size() - mostLines;
        m_notices->show({tr("%Ln CVEs newly exploited in the wild", "", exploited.size()),
                         shortened(exploited, tr("and %Ln more", "", more))});
    }
    if (!watched.isEmpty()) {
        const int more = watched.size() - mostLines;
        m_notices->show({tr("%Ln new on your watchlist", "", watched.size()),
                         shortened(watched, tr("and %Ln more", "", more))});
    }
}
