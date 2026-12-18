#pragma once

#include <QList>
#include <QObject>

#include "fetcher.h"
#include "notices.h"
#include "store.h"

// Tells the user what a fetch brought that should not wait until they next
// look: a CVE newly known to be exploited, and anything new that names a word
// on their watchlist. One notice of each per fetch, however much arrived.
class Announcer : public QObject {
    Q_OBJECT

public:
    Announcer(Store *store, Fetcher *fetcher, QObject *parent = nullptr);

    // Where the notices go; none until this is set.
    void setNotices(Notices *notices) { m_notices = notices; }
    // While the user is looking at the window, what arrives is in front of
    // them already.
    void setWatching(bool watching);

    // Whether the user wants to be told at all. Kept in the store.
    bool enabled() const;
    void setEnabled(bool enabled);

private:
    void arrived(const QList<Item> &items);
    void announce();

    Store *m_store;
    Fetcher *m_fetcher;
    Notices *m_notices = nullptr;
    bool m_watching = false;
    QList<Item> m_arrived;
};
