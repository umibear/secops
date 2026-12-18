#pragma once

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

// One row of a list, as a pane builds it and the window draws it. The window
// reads a row's fields by the names they have here, and a name it reads that
// is not one of them fails the tests.
//
// Every pane fills the first group. What follows belongs to the panes named,
// and stays empty on the rows of the others.
struct Row {
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString kind MEMBER kind)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString url MEMBER url)
    Q_PROPERTY(qint64 t MEMBER t)
    Q_PROPERTY(bool read MEMBER read)
    Q_PROPERTY(bool watched MEMBER watched)
    Q_PROPERTY(QStringList ids MEMBER ids)
    Q_PROPERTY(bool group MEMBER group)
    Q_PROPERTY(bool open MEMBER open)
    Q_PROPERTY(bool child MEMBER child)
    Q_PROPERTY(int count MEMBER count)
    Q_PROPERTY(int unread MEMBER unread)
    Q_PROPERTY(QString sev MEMBER sev)
    Q_PROPERTY(int rank MEMBER rank)
    Q_PROPERTY(QString cve MEMBER cve)
    Q_PROPERTY(QString src MEMBER src)
    Q_PROPERTY(QString tint MEMBER tint)
    Q_PROPERTY(QString score MEMBER score)
    Q_PROPERTY(int replies MEMBER replies)
    Q_PROPERTY(QString project MEMBER project)
    Q_PROPERTY(QString rest MEMBER rest)
    Q_PROPERTY(int cves MEMBER cves)
    Q_PROPERTY(QString eco MEMBER eco)
    Q_PROPERTY(QString pkg MEMBER pkg)
    Q_PROPERTY(QString id MEMBER id)
    Q_PROPERTY(QString by MEMBER by)
    Q_PROPERTY(QString fixed MEMBER fixed)
    Q_PROPERTY(int unfixed MEMBER unfixed)
    Q_PROPERTY(QString vendor MEMBER vendor)
    Q_PROPERTY(QString product MEMBER product)
    Q_PROPERTY(QString flaw MEMBER flaw)
    Q_PROPERTY(QString due MEMBER due)
    Q_PROPERTY(bool ransom MEMBER ransom)
    Q_PROPERTY(qint64 finish MEMBER finish)
    Q_PROPERTY(QString format MEMBER format)
    Q_PROPERTY(double weight MEMBER weight)
    Q_PROPERTY(bool onsite MEMBER onsite)

public:
    QString key = {};  // no other row of its list has it
    QString kind = {}; // news, oss, advisory, kev or ctf
    QString title = {};
    QString url = {};
    qint64 t = 0;         // when it was published, or when a CTF starts
    bool read = false;
    bool watched = false; // names something on the watchlist
    QStringList ids = {}; // the stored items it stands for
    // A row that holds several things, whether it is unfolded, and whether
    // this is one of the things it holds.
    bool group = false;
    bool open = false;
    bool child = false;
    int count = 0;  // how many it holds
    int unread = 0; // and how many of those are unread

    // Headlines and advisories.
    QString sev = {}; // the severity as it was stated
    int rank = 0;     // and as a number: critical 4 down to low 1, none 0
    // Advisories and exploited CVEs.
    QString cve = {};

    // Headlines.
    QString src = {};     // the source's name on the row
    QString tint = {};    // the theme color that name is written in
    QString score = {};   // a CVSS score, when a post states one
    int replies = 0;      // a thread's posts after the first
    QString project = {}; // whose threads a folded row holds
    QString rest = {};    // its newest thread's subject, without the project
    int cves = 0;         // how many CVEs those threads announce

    // Advisories.
    QString eco = {};   // the ecosystem or vendor, as its label
    QString pkg = {};   // the package, or the vendor's name for the advisory
    QString id = {};    // the CVE or the advisory's own id
    QString by = {};    // the vendor's full name, on a vendor's advisory only
    QString fixed = {}; // the version that fixes it, or nothing
    int unfixed = 0;    // how many of a package's advisories have no fix

    // Exploited CVEs.
    QString vendor = {};
    QString product = {};
    QString flaw = {};   // CISA's name for it, without the vendor and product
    QString due = {};    // the date federal agencies must patch by
    bool ransom = false; // known to be used by ransomware

    // CTFs.
    qint64 finish = 0;
    QString format = {};
    double weight = 0;
    bool onsite = false;

    bool operator==(const Row &) const = default;
};
