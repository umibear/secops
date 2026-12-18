// The parsers, handed whatever libFuzzer can think of. Every parser gets the
// same bytes: one that is given another's format is to turn it down, and none
// may crash, hang or read past what it was given. What a parser does keep has
// to hold to what the rest of the app counts on, checked here.
//
// Built by bin/fuzz, with Clang.

#include <QByteArray>
#include <QList>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>

#include "parse.h"

namespace {

[[noreturn]] void broke(const char *promise, const Item &item) {
    std::fprintf(stderr, "A parser kept an item %s: %s\n", promise, qPrintable(item.id.left(200)));
    std::abort();
}

// Nothing that moves the cursor or turns the text around.
bool readsAsWritten(const QString &text) {
    for (const QChar c : text) {
        const char16_t code = c.unicode();
        if (c.category() == QChar::Other_Control || (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069))
            return false;
    }
    return true;
}

void check(const std::optional<QList<Item>> &items) {
    if (!items)
        return;
    for (const Item &item : *items) {
        if (item.id.isEmpty())
            broke("with no id", item);
        if (item.title.size() > 300)
            broke("with a title longer than a row shows", item);
        if (!readsAsWritten(item.title))
            broke("whose title does not read as it was written", item);
        if (!item.url.isEmpty() && !Parse::isWebUrl(item.url))
            broke("whose link is not a web link", item);
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));

    check(Parse::feed(bytes, "FUZZ"));
    check(Parse::ossSecurity(bytes));
    for (const char *vendor : {"cisco", "fortinet", "paloalto"})
        check(Parse::vendorAdvisories(bytes, vendor));
    check(Parse::advisories(bytes, "npm"));
    check(Parse::kev(bytes));
    check(Parse::ctfs(bytes));

    (void)Parse::infocon(bytes);
    (void)Parse::topPorts(bytes);
    (void)Parse::onlineBotnetServers(bytes);
    (void)Parse::epss(bytes, "CVE-2026-0001");
    (void)Parse::release(bytes);
    (void)Parse::decodeEntities(QString::fromUtf8(bytes));
    return 0;
}
