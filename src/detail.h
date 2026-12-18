#pragma once

#include <QString>
#include <QVariantMap>

#include "store.h"

// Everything the store holds about one CVE, for the details the window shows.
namespace Detail {

// The CVE, its entry in CISA's catalog when it has one, and every link that
// can be opened about it: the NVD's page first, then the advisories that are
// about it and the headlines and posts that name it, newest first. Its score
// is not here: that is asked of FIRST.
QVariantMap build(const Store &store, const QString &cve);

} // namespace Detail
