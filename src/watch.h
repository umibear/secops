#pragma once

#include <QRegularExpression>
#include <QStringList>

#include "store.h"

// The user's watchlist: vendors, products, any words. A thing is on it when
// it names one of them as a whole word, in any case.
namespace Watch {

// One pattern for every word, each as a word of its own. With no words it
// matches nothing.
QRegularExpression pattern(const QStringList &words);
// What of an item the words are looked for in: a title, and for an exploited
// CVE or an advisory also the vendor, product or package it is about.
QString text(const Item &item);

} // namespace Watch
