#include "watch.h"

QRegularExpression Watch::pattern(const QStringList &words) {
    if (words.isEmpty())
        return QRegularExpression("(?!)");
    QStringList escaped;
    for (const QString &word : words)
        escaped << QRegularExpression::escape(word);
    return QRegularExpression("\\b(?:" + escaped.join('|') + ")\\b", QRegularExpression::CaseInsensitiveOption);
}

QString Watch::text(const Item &item) {
    QStringList parts;
    for (const char *key : {"vendor", "product", "pkg"})
        parts << item.extra.value(QLatin1String(key)).toString();
    parts << item.title;
    return parts.join(' ');
}
