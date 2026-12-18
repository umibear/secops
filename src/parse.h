#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QList>
#include <QString>
#include <optional>

#include "store.h"

// Turns what a source answered into items. Every function is pure, takes the
// bytes as they came, and answers nothing (nullopt) for a body that is not
// what the source sends: an error page, a truncated file, another format.
// What they read was written by strangers, so nothing here trusts a length,
// a link or an id.
namespace Parse {

// "&amp;", "&#8217;" and their kind as the characters they stand for.
QString decodeEntities(const QString &text);
// Only http and https links of a link's length are ever kept or opened.
bool isWebUrl(const QString &url);

// The headlines of an RSS 2.0 or Atom feed, as news from `source`.
std::optional<QList<Item>> feed(const QByteArray &xml, const QString &source);
// The oss-security list's posts, with the severity a post states.
std::optional<QList<Item>> ossSecurity(const QByteArray &xml);
// GitHub's advisories for one ecosystem.
std::optional<QList<Item>> advisories(const QByteArray &json, const QString &ecosystem);
// A network vendor's own advisories, from its feed: "cisco", "fortinet" or
// "paloalto". Each feed says an advisory's severity and CVEs its own way,
// and none of an advisory's text is kept.
std::optional<QList<Item>> vendorAdvisories(const QByteArray &xml, const QString &vendor);
// The vendor's name in words, as Cisco's terms ask of what shows its feed.
QString vendorName(const QString &vendor);
// CISA's Known Exploited Vulnerabilities catalog.
std::optional<QList<Item>> kev(const QByteArray &json);
// CTFtime's events.
std::optional<QList<Item>> ctfs(const QByteArray &json);

// SANS ISC's threat level: green, yellow, orange or red.
std::optional<QString> infocon(const QByteArray &json);
// SANS ISC's most attacked ports, as [{port, records}], most attacked first.
std::optional<QJsonArray> topPorts(const QByteArray &json);
// How many of Feodo Tracker's botnet servers are online.
std::optional<int> onlineBotnetServers(const QByteArray &json);
// FIRST's EPSS answer for one CVE as {score, percentile, date}, the first two
// from 0 to 1; an empty object when FIRST has no score for it.
std::optional<QJsonObject> epss(const QByteArray &json, const QString &cve);

// The version of the newest release GitHub lists for the app, as "1.2.3".
std::optional<QString> release(const QByteArray &json);

} // namespace Parse
