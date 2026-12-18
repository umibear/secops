#include "watch.h"

QRegularExpression Watch::pattern(const QStringList &words) {
    // A word of its own has no letter, digit or underscore against it. That
    // is asked of each end that is one of those itself, so a word that starts
    // or ends with a dot or a dash, ".net", is found standing alone as well
    // as in "ASP.NET"; \b would find it only in the second.
    static const QRegularExpression wordCharacter("^\\w$");
    QStringList alternatives;
    for (const QString &word : words) {
        if (word.isEmpty())
            continue;
        const bool startsAsWord = wordCharacter.match(word.left(1)).hasMatch();
        const bool endsAsWord = wordCharacter.match(word.right(1)).hasMatch();
        alternatives << (startsAsWord ? "(?<!\\w)" : "") + QRegularExpression::escape(word) + (endsAsWord ? "(?!\\w)" : "");
    }
    if (alternatives.isEmpty())
        return QRegularExpression("(?!)");
    return QRegularExpression("(?:" + alternatives.join('|') + ")", QRegularExpression::CaseInsensitiveOption);
}

QString Watch::text(const Item &item) {
    QStringList parts;
    for (const char *key : {"vendor", "product", "pkg"})
        parts << item.extra.value(QLatin1String(key)).toString();
    parts << item.title;
    return parts.join(' ');
}
