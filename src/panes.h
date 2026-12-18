#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "store.h"

// Each pane's list, built from the store and from what the user has chosen.
// Nothing here keeps anything or asks the network: the same store and the
// same view give the same rows.
namespace Panes {

// What the user has chosen, and what the window is doing just now.
struct View {
    qint64 now = 0; // seconds since the epoch
    QString search;
    QStringList topics, words, ecosystems, feeds, off;
    bool allSeverities = false;
    bool unreadOnly = false;
    // Rows read since the lists last left the read ones out, which keep
    // their place until then.
    QSet<QString> lingering;
    // The rows that hold several things and are open.
    QSet<QString> unfolded;
};

struct News {
    QList<QVariantMap> rows;
    int headlines = 0; // before the topics chose among them
    int shown = 0;
    int unread = 0;
    int watched = 0; // unread and on the watchlist
    int fresh = 0;   // unread and of the last day
};

struct Vulns {
    QList<QVariantMap> rows;
    int unread = 0;
    int watched = 0;
};

struct Kev {
    QList<QVariantMap> rows;
    int unread = 0;
    int watched = 0;
    int week = 0;  // added to the catalog in the last seven days
    int total = 0; // in the whole catalog
};

// The topics a headline can be on, in the order they are offered.
const QStringList &topics();

// Headlines of the last week, and the mailing list's threads folded by project.
News news(const Store &store, const View &view);
// Advisories of the last three months, a row for each package.
Vulns vulns(const Store &store, const View &view);
// The exploited CVEs added in the last three months.
Kev kev(const Store &store, const View &view);
// The CTFs that are not over, soonest first.
QList<QVariantMap> ctfs(const Store &store, const View &view);

// Whether a row is read and the lists are leaving those out.
bool leftOut(const View &view, const QVariantMap &row, const QList<QVariantMap> &children = {});

} // namespace Panes
