#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include "fetcher.h"
#include "notices.h"
#include "store.h"
#include "transport.h"

// What SecOps does with no window: `secops --fetch`, which a timer runs, and
// `secops --status`, which a bar reads.
namespace Background {

// The file held by whoever is fetching into the user's store: the open
// window, or a background fetch. Two at once would ask every source twice.
QString lockPath();

// Fetches what is due, once, and tells the desktop what is new. Returns when
// every source has answered, with a line for each that could not be read.
QStringList fetch(Store *store, Transport *transport, Notices *notices, Clock clock = {});

// What is waiting, as one line of JSON: the threat level and the unread
// counts the window would show, read from the store without fetching.
QByteArray status(Store *store, Clock clock = {});

} // namespace Background
