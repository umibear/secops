#pragma once

#include <QList>
#include <QString>

#include "row.h"

// What the rows of every pane are made with.
namespace Rows {

// The most rows a list is given; past this nobody is reading any more.
inline constexpr int most = 300;
inline constexpr qint64 day = 86400;

// One row and, when it holds several things and is unfolded, theirs.
struct Entry {
    Row row;
    QList<Row> children;
    QString text;     // what a topic's words are looked for in
    bool own = false; // from a feed the user added
};

// The rows as a list shows them: each entry's, and its children's when open.
QList<Row> flatten(const QList<Entry> &entries);
int unread(const QList<Entry> &entries);
// Unread rows that are on the watchlist.
int watchedUnread(const QList<Entry> &entries);

// Severity as a number to sort and color by: critical 4 down to low 1, and
// 0 for none stated.
int rank(const QString &severity);
// Which of the theme's colors a source's name is written in.
QString tint(const QString &source);
// What an ecosystem or a vendor is called on a row: PHP, NODE, PALO ALTO.
QString ecosystemLabel(const QString &ecosystem);
// The first CVE a text names, in capitals, or nothing.
QString cveIn(const QString &text);
// Whether a text names this CVE, and not a longer one that starts the same.
bool names(const QString &text, const QString &cve);

} // namespace Rows
