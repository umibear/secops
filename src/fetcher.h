#pragma once

#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <functional>

#include "store.h"
#include "transport.h"

// Seconds since the epoch. Tests hand in a clock they move themselves.
using Clock = std::function<qint64()>;

// Asks each source for its news when its turn comes, and puts what comes back
// in the store. It never asks a source more often than its interval, sends
// what the source needs to answer "nothing new", and stays away from one that
// said to slow down.
class Fetcher : public QObject {
    Q_OBJECT

public:
    Fetcher(Store *store, Transport *transport, Clock clock, QObject *parent = nullptr);

    // A site whose headlines are read: one the app comes with, or one the
    // user added.
    struct Feed {
        QString id;   // what its settings and its fetches go by
        QString code; // what its rows are labelled with: THN, VENDOR
        QString name;
        QString url;
    };
    // The ones the app comes with, the mailing list among them.
    static QList<Feed> builtIn();
    // What a feed at this address is called: its id from the whole address,
    // its name and code from the host.
    static Feed custom(const QString &url);
    // The user's own feeds, by address, and the built-in ones turned off, by id.
    void setFeeds(const QStringList &urls);
    void setOff(const QStringList &ids);
    // Takes all of the above, and the ecosystems, from the store.
    void readSettings();

    // The advisory ecosystems to ask GitHub for.
    static QStringList allEcosystems();
    // The network vendors whose own advisories can be read as well. They
    // are chosen with the ecosystems, and none is on until the user says.
    static QStringList vendors() { return {"cisco", "fortinet", "paloalto"}; }
    // What a vendor is called where its advisories are shown: its licence
    // asks for the name in words.
    static QString vendorName(const QString &vendor);
    // The ones turned on until the user chooses.
    static QStringList defaultEcosystems() { return {"composer", "npm"}; }
    void setEcosystems(const QStringList &ecosystems);

    // Starts every fetch that is due. A refresh the user asked for shortens a
    // source's wait to a minute, and not below.
    void fetchDue(bool asked = false);
    // Seconds until the next source is due.
    qint64 nextDueIn() const;

    bool busy() const { return !m_inFlight.isEmpty(); }
    // One line per source that could not be read, in the user's language.
    QStringList problems() const { return m_problems.values(); }

signals:
    // Items of this kind were saved: news, oss, advisory, kev, ctf or intel;
    // or "release", when the newest version's number was.
    void saved(const QString &kind);
    // These were not in the store before. A source's first answer, which
    // brings its whole backlog, is not announced.
    void arrived(const QList<Item> &items);
    void busyChanged();
    void problemsChanged();

private:
    struct Source {
        QString id;
        QString name;
        int interval = 3600;
        int timeoutMs = 30000;
        // A source whose address never changes can be asked "anything new?".
        bool conditional = true;
        // What may not be there yet: "not found" is then an answer, not a problem.
        bool optional = false;
        // Asked at its interval and no sooner, however often a refresh is asked for.
        bool unhurried = false;
        std::function<QUrl(qint64 now)> url;
        QList<QPair<QByteArray, QByteArray>> headers;
        // Saves the body and says what kind it was, or nothing when the body
        // was not the source's.
        std::function<QString(const QByteArray &body, qint64 now)> take;
    };

    void add(Source source);
    void keep(const QString &source, QList<Item> items, qint64 now);
    void addFeed(const QString &id, const QString &code, const QString &name, const QString &url);
    void adoptRows();
    bool enabled(const Source &source) const;
    qint64 wait(const Source &source, qint64 now, bool asked) const;
    void fetch(const Source &source, qint64 now);
    void finished(const Source &source, const Response &response);
    void setProblem(const QString &id, const QString &problem);

    Store *m_store;
    Transport *m_transport;
    Clock m_clock;
    QList<Source> m_sources;
    QStringList m_ecosystems, m_off;
    QSet<QString> m_inFlight;
    QMap<QString, QString> m_problems;
};
