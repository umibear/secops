#include "detail.h"

#include <QDateTime>
#include <QTimeZone>
#include <algorithm>

#include "fetcher.h"
#include "rows.h"

using namespace Rows;

QVariantMap Detail::build(const Store &store, const QString &cve) {
    QVariantMap detail{{"cve", cve}};
    // Everything the details can open, the NVD's page first. The window
    // writes the words for that one, since they are not anyone's title.
    QVariantList links{QVariantMap{{"kind", "nvd"}, {"url", "https://nvd.nist.gov/vuln/detail/" + cve}}};

    // The store finds candidates by text; each is then checked for this very CVE.
    for (const Item &item : store.items("kev", 0, cve)) {
        if (item.extra.value("cve").toString().compare(cve, Qt::CaseInsensitive) != 0)
            continue;
        detail.insert("kev", QVariantMap{
                                 {"vendor", item.extra.value("vendor").toString()},
                                 {"product", item.extra.value("product").toString()},
                                 {"title", item.title},
                                 {"about", item.extra.value("about").toString()},
                                 {"action", item.extra.value("action").toString()},
                                 {"added", QDateTime::fromSecsSinceEpoch(item.time, QTimeZone::UTC).date().toString(Qt::ISODate)},
                                 {"due", item.extra.value("due").toString()},
                                 {"ransom", item.extra.value("ransom").toBool()},
                             });
        break;
    }
    for (const Item &item : store.items("advisory", 0, cve)) {
        // A vendor's advisory may be about several CVEs.
        if (item.extra.value("cve").toString().compare(cve, Qt::CaseInsensitive) != 0
            && !names(item.extra.value("cves").toString(), cve))
            continue;
        const QString severity = item.extra.value("sev").toString();
        const bool vendor = Fetcher::vendors().contains(item.source);
        links << QVariantMap{
            {"kind", "advisory"},
            {"vendor", vendor},
            {"source", ecosystemLabel(item.source)},
            {"pkg", vendor ? item.extra.value("name").toString() : item.extra.value("pkg").toString()},
            {"title", item.title},
            {"sev", severity},
            {"rank", rank(severity)},
            {"fixed", item.extra.value("fixed").toString()},
            {"url", item.url},
            {"t", item.time},
        };
    }
    QList<Item> mentions;
    for (const char *kind : {"news", "oss"}) {
        for (const Item &item : store.items(kind, 0, cve)) {
            if (names(item.title, cve))
                mentions << item;
        }
    }
    std::stable_sort(mentions.begin(), mentions.end(), [](const Item &a, const Item &b) { return a.time > b.time; });
    for (const Item &item : std::as_const(mentions)) {
        links << QVariantMap{
            {"kind", item.kind},   {"source", item.source}, {"tint", tint(item.source)},
            {"title", item.title}, {"url", item.url},       {"t", item.time},
        };
    }
    detail.insert("links", links);
    return detail;
}
