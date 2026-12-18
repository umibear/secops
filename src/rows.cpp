#include "rows.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>

QList<QVariantMap> Rows::flatten(const QList<Entry> &entries) {
    QList<QVariantMap> rows;
    for (const Entry &entry : entries) {
        rows << entry.row;
        if (entry.row.value("open").toBool())
            rows << entry.children;
    }
    return rows;
}

int Rows::unread(const QList<Entry> &entries) {
    return std::count_if(entries.begin(), entries.end(), [](const Entry &e) { return !e.row.value("read").toBool(); });
}

// Unread rows that are on the watchlist.
int Rows::watchedUnread(const QList<Entry> &entries) {
    return std::count_if(entries.begin(), entries.end(), [](const Entry &e) {
        return e.row.value("watched").toBool() && !e.row.value("read").toBool();
    });
}

// Severity as a number to sort and color by: critical 4 down to low 1, and
// 0 for none stated. Mailing lists say "important" and "moderate".
int Rows::rank(const QString &severity) {
    if (severity == "critical")
        return 4;
    if (severity == "high" || severity == "important")
        return 3;
    if (severity == "medium" || severity == "moderate")
        return 2;
    return severity == "low" ? 1 : 0;
}

// Which of the theme's colors a source's name is written in.
QString Rows::tint(const QString &source) {
    static const QHash<QString, QString> tints{
        {"THN", "red"}, {"KREBS", "yellow"}, {"DARKREAD", "magenta"}, {"RECORD", "cyan"}, {"SECAFF", "green"},
    };
    return tints.value(source, "foreground");
}

QString Rows::ecosystemLabel(const QString &ecosystem) {
    static const QHash<QString, QString> labels{
        {"composer", "PHP"}, {"npm", "NODE"}, {"pip", "PYTHON"}, {"go", "GO"}, {"rust", "RUST"}, {"maven", "JAVA"},
        {"paloalto", "PALO ALTO"},
    };
    return labels.value(ecosystem, ecosystem.toUpper());
}

// The first CVE a text names, in capitals, or nothing.
QString Rows::cveIn(const QString &text) {
    static const QRegularExpression cve("\\bCVE-[0-9]{4}-[0-9]{4,}\\b", QRegularExpression::CaseInsensitiveOption);
    return cve.match(text).captured(0).toUpper();
}

// Whether a text names this CVE, and not a longer one that starts the same.
bool Rows::names(const QString &text, const QString &cve) {
    static const QRegularExpression any("\\bCVE-[0-9]{4}-[0-9]{4,}\\b", QRegularExpression::CaseInsensitiveOption);
    auto matches = any.globalMatch(text);
    while (matches.hasNext()) {
        if (matches.next().captured(0).compare(cve, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}
