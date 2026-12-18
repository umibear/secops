#pragma once

#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>

#include "announcer.h"
#include "fetcher.h"
#include "rowmodel.h"
#include "store.h"
#include "transport.h"
#include "watch.h"

// The briefing: what each list in the window shows, built from the store,
// and everything the window can do to it.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(RowModel *news READ news CONSTANT)
    Q_PROPERTY(RowModel *vulns READ vulns CONSTANT)
    Q_PROPERTY(RowModel *kev READ kev CONSTANT)
    Q_PROPERTY(RowModel *ctf READ ctf CONSTANT)

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(qint64 now READ now NOTIFY nowChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QStringList problems READ problems NOTIFY problemsChanged)
    Q_PROPERTY(QString storeError READ storeError CONSTANT)

    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(QStringList topicNames READ topicNames CONSTANT)
    Q_PROPERTY(QStringList topics READ topics NOTIFY filtersChanged)
    Q_PROPERTY(QStringList words READ words NOTIFY filtersChanged)
    Q_PROPERTY(QVariantList ecosystemList READ ecosystemList CONSTANT)
    Q_PROPERTY(QStringList ecosystems READ ecosystems NOTIFY filtersChanged)
    Q_PROPERTY(bool allSeverities READ allSeverities NOTIFY filtersChanged)
    // Where the headlines come from: the sites the app comes with, as
    // { id, name }, which of them are turned off, and the user's own feeds,
    // as { code, url }.
    Q_PROPERTY(QVariantList sites READ sites CONSTANT)
    Q_PROPERTY(QStringList sitesOff READ sitesOff NOTIFY filtersChanged)
    Q_PROPERTY(QVariantList feeds READ feeds NOTIFY filtersChanged)
    // Whether the lists leave out what has been read.
    Q_PROPERTY(bool unreadOnly READ unreadOnly NOTIFY filtersChanged)
    // Whether the desktop is told of a new exploited CVE or watchlist match.
    Q_PROPERTY(bool notify READ notify NOTIFY filtersChanged)

    Q_PROPERTY(int headlines READ headlines NOTIFY statusChanged)
    Q_PROPERTY(int headlinesShown READ headlinesShown NOTIFY statusChanged)
    Q_PROPERTY(int fresh READ fresh NOTIFY statusChanged)
    Q_PROPERTY(int unreadNews READ unreadNews NOTIFY statusChanged)
    Q_PROPERTY(int unreadVulns READ unreadVulns NOTIFY statusChanged)
    Q_PROPERTY(int unreadKev READ unreadKev NOTIFY statusChanged)
    Q_PROPERTY(int kevWeek READ kevWeek NOTIFY statusChanged)
    Q_PROPERTY(int kevTotal READ kevTotal NOTIFY statusChanged)
    // Unread rows, in every pane, that name something on the user's watchlist.
    Q_PROPERTY(int watched READ watched NOTIFY statusChanged)

    Q_PROPERTY(QString infocon READ infocon NOTIFY intelChanged)
    Q_PROPERTY(QVariantList ports READ ports NOTIFY intelChanged)
    Q_PROPERTY(QString portsDate READ portsDate NOTIFY intelChanged)
    Q_PROPERTY(int botnets READ botnets NOTIFY intelChanged)

    // The version of a SecOps newer than this one, once one is out.
    Q_PROPERTY(QString newer READ newer NOTIFY releaseChanged)
    // Whether the app launcher runs the very file this is, so that a newer
    // one has to be put there with --install.
    Q_PROPERTY(bool pinned READ pinned NOTIFY releaseChanged)

    // What is known about one CVE, while its details are open; empty otherwise.
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailChanged)

public:
    // Tests hand in a store in a temp directory, a network that plays back
    // recorded answers, and a clock they move.
    Backend(Store *store, Transport *transport, Clock clock = {}, QObject *parent = nullptr);

    // Fetches what is due and keeps doing so. The app calls it once.
    void start();
    // What opens a link: the desktop's browser, unless a test says otherwise.
    void setOpener(std::function<void(const QUrl &)> opener) { m_open = std::move(opener); }
    // What takes copied text: the clipboard, unless a test says otherwise.
    void setCopier(std::function<void(const QString &)> copier) { m_copy = std::move(copier); }
    // Where notices of what a fetch brought go while the window is not the
    // one in front. None are sent until this is set.
    void setNotices(Notices *notices) { m_announcer.setNotices(notices); }
    // Builds every list from the store again, after something else wrote to it.
    void reload();

    RowModel *news() { return &m_news; }
    RowModel *vulns() { return &m_vulns; }
    RowModel *kev() { return &m_kev; }
    RowModel *ctf() { return &m_ctf; }

    bool active() const { return m_active; }
    void setActive(bool active);
    qint64 now() const { return m_now; }
    bool busy() const { return m_fetcher.busy(); }
    QStringList problems() const { return m_fetcher.problems(); }
    QString storeError() const { return m_store->error(); }

    QString search() const { return m_search; }
    void setSearch(const QString &search);
    QStringList topicNames() const;
    QStringList topics() const { return m_topics; }
    QStringList words() const { return m_words; }
    QVariantList ecosystemList() const;
    QStringList ecosystems() const { return m_ecosystems; }
    bool allSeverities() const { return m_allSeverities; }
    QVariantList sites() const;
    QStringList sitesOff() const { return m_off; }
    QVariantList feeds() const;
    bool unreadOnly() const { return m_unreadOnly; }
    bool notify() const { return m_announcer.enabled(); }

    int headlines() const { return m_headlines; }
    int headlinesShown() const { return m_headlinesShown; }
    int fresh() const { return m_fresh; }
    int unreadNews() const { return m_unreadNews; }
    int unreadVulns() const { return m_unreadVulns; }
    int unreadKev() const { return m_unreadKev; }
    int kevWeek() const { return m_kevWeek; }
    int kevTotal() const { return m_kevTotal; }
    int watched() const { return m_watchedNews + m_watchedVulns + m_watchedKev; }

    QString infocon() const { return m_infocon; }
    QVariantList ports() const { return m_ports; }
    QString portsDate() const { return m_portsDate; }
    int botnets() const { return m_botnets; }
    QVariantMap detail() const { return m_detail; }
    QString newer() const;
    bool pinned() const { return m_pinned; }
    void setPinned(bool pinned);

    // A pane is "news", "vulns", "kev" or "ctf"; an index is a row of its list.
    // What Return does to a row: unfolds one that holds several, shows an
    // exploited CVE's details, opens any other row's link. The row is then read.
    Q_INVOKABLE void activate(const QString &pane, int index);
    // Opens the row's link in the browser, whatever the row.
    Q_INVOKABLE void openInBrowser(const QString &pane, int index);
    // Shows what is known about the CVE a row names: its catalog entry, its
    // advisories, where it was mentioned, and how likely FIRST's EPSS thinks
    // its exploitation. False when the row names none.
    Q_INVOKABLE bool showDetail(const QString &pane, int index);
    Q_INVOKABLE void closeDetail();
    // Opens one of the links the details list.
    Q_INVOKABLE void openDetailLink(int index);
    // The CVE a row names, or nothing.
    Q_INVOKABLE QString cveAt(const QString &pane, int index) const;
    // Put the row's link, or the CVE it names, on the clipboard. Each
    // returns what it copied, and nothing when the row has none.
    Q_INVOKABLE QString copyLink(const QString &pane, int index);
    Q_INVOKABLE QString copyCve(const QString &pane, int index);
    // The same for the CVE whose details are open.
    Q_INVOKABLE QString copyDetailCve();
    Q_INVOKABLE void toggleRead(const QString &pane, int index);
    Q_INVOKABLE void markAllRead(const QString &pane);
    // Every list at once: what each shows now, as markAllRead does for one.
    Q_INVOKABLE void markEverythingRead();
    // The source's own page for a pane, "intel" included.
    Q_INVOKABLE void openSite(const QString &pane);
    Q_INVOKABLE void refresh();
    // Opens the page the newest release is on.
    Q_INVOKABLE void openRelease();

    Q_INVOKABLE void toggleTopic(const QString &topic);
    // The user's watchlist: vendors, products, anything. A headline with one
    // of its words always shows, and a row in any pane that names one is
    // marked. False when the word is not one a row could be matched by.
    Q_INVOKABLE bool addWord(const QString &word);
    Q_INVOKABLE void removeWord(const QString &word);
    // Turns one of the sites the app comes with off or on.
    Q_INVOKABLE void toggleSource(const QString &id);
    // Adds an RSS or Atom feed of the user's own, whose headlines all show,
    // whatever the topics. Returns what is wrong with the address, in the
    // user's language, or nothing when it was added.
    Q_INVOKABLE QString addFeed(const QString &address);
    Q_INVOKABLE void removeFeed(const QString &address);
    Q_INVOKABLE void toggleEcosystem(const QString &ecosystem);
    Q_INVOKABLE void toggleAllSeverities();
    // Leaves what has been read out of every list. A row read while this is
    // on stays where it is until the next fetch the user asks for, so the
    // list does not move under the hand; a search still reaches everything.
    Q_INVOKABLE void toggleUnreadOnly();
    Q_INVOKABLE void toggleNotify();

signals:
    void activeChanged();
    void nowChanged();
    void busyChanged();
    void problemsChanged();
    void searchChanged();
    void filtersChanged();
    void statusChanged();
    void intelChanged();
    void detailChanged();
    void releaseChanged();

private:
    RowModel *model(const QString &pane);
    const RowModel *model(const QString &pane) const;
    void rebuild(const QString &pane);
    void rebuildNews();
    void rebuildVulns();
    void rebuildKev();
    void rebuildCtf();
    void rebuildIntel();
    void rebuildWatched();
    QRegularExpression watchlist() const { return Watch::pattern(m_words); }
    bool leftOut(const QVariantMap &row, const QList<QVariantMap> &children = {}) const;
    void linger(const QVariantMap &row);
    void scheduleNextFetch();
    void buildDetail(const QString &cve);
    void askEpss(const QString &cve);
    void forgetOldScores();

    Store *m_store;
    Transport *m_transport;
    Clock m_clock;
    Fetcher m_fetcher;
    Announcer m_announcer;
    std::function<void(const QUrl &)> m_open;
    bool m_pinned = false;
    std::function<void(const QString &)> m_copy;
    RowModel m_news, m_vulns, m_kev, m_ctf;
    QTimer m_minute, m_due;
    bool m_active = false;
    bool m_started = false;
    // Whether anything has been fetched since the app started: without that,
    // as under --offline, a CVE's score is not asked for either.
    bool m_fetching = false;
    QVariantMap m_detail;
    qint64 m_now = 0;

    QString m_search;
    QStringList m_topics, m_words, m_ecosystems, m_feeds, m_off;
    bool m_allSeverities = false;
    bool m_unreadOnly = false;
    // Rows read since the lists last left the read ones out.
    QSet<QString> m_lingering;
    // The CVEs whose scores FIRST is being asked for just now.
    QSet<QString> m_epssAsking;
    QSet<QString> m_unfolded;

    int m_headlines = 0, m_headlinesShown = 0, m_fresh = 0;
    int m_unreadNews = 0, m_unreadVulns = 0, m_unreadKev = 0;
    int m_kevWeek = 0, m_kevTotal = 0;
    int m_watchedNews = 0, m_watchedVulns = 0, m_watchedKev = 0;
    QString m_infocon, m_portsDate;
    QVariantList m_ports;
    int m_botnets = -1;
};
