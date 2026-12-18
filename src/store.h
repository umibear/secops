#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// One thing the briefing shows: a headline, a mailing-list post, an advisory,
// an exploited CVE or a CTF. What only one kind has lives in extra.
struct Item {
    QString id;     // the same across fetches: a source and a link, a GHSA id, "kev:CVE-…"
    QString kind;   // news, oss, advisory, kev, ctf
    QString source; // THN, OSS-SEC, npm, KEV, …
    QString title;
    QString url;
    qint64 time = 0; // seconds since the epoch: published, added or starting
    QJsonObject extra;
    bool read = false; // the store's to set; ignored when an item is saved
};

// Everything SecOps keeps between runs, in one SQLite file: the items, which
// of them were read, and the settings. Used from the GUI thread only. The
// file carries the version of its tables, and is brought up to this one's
// when it is opened.
class Store {
public:
    // Tests pass a path in a temp directory; the app passes defaultPath().
    explicit Store(const QString &path);
    ~Store();
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;

    // The one place the user's data directory is decided.
    static QString defaultPath();

    bool ok() const { return m_error.isEmpty(); }
    QString error() const { return m_error; }

    // Adds new items and refreshes known ones, leaving read state alone.
    // Returns the ids of those that were new.
    QStringList save(const QList<Item> &items);
    // Newest first. A search looks through titles and extra's text, and
    // reaches every item of the kind whatever `since` says.
    QList<Item> items(const QString &kind, qint64 since = 0, const QString &search = {}) const;
    int count(const QString &kind, qint64 since = 0) const;
    void setRead(const QStringList &ids, bool read);
    // Drops items of a kind older than `before`, or not among `keep`.
    void removeOlder(const QString &kind, qint64 before);
    void removeAllBut(const QString &kind, const QStringList &keep);
    // Puts `prefix` before the id of every item of this kind and source that
    // does not start with it yet.
    void prefixIds(const QString &kind, const QString &source, const QString &prefix);
    // Drops every item whose id starts with `prefix`.
    void removeByIdPrefix(const QString &prefix);

    QString value(const QString &key, const QString &fallback = {}) const;
    void setValue(const QString &key, const QString &value);
    void removeValue(const QString &key);
    // The keys that start with `prefix`.
    QStringList keys(const QString &prefix) const;
    QStringList list(const QString &key, const QStringList &fallback = {}) const;
    void setList(const QString &key, const QStringList &values);

private:
    bool run(const QString &sql);
    void migrate();

    QString m_connection;
    QString m_error;
};
