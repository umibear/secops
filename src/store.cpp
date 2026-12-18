#include "store.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

namespace {

// What a search matches: the title, the source, and every text value in
// extra, lowercased. Kept in its own column so a search for "vendor" finds
// the vendor and not every row whose JSON has that key.
QString haystack(const Item &item) {
    QStringList parts{item.title, item.source};
    for (auto it = item.extra.begin(); it != item.extra.end(); ++it)
        if (it.value().isString())
            parts << it.value().toString();
    return parts.join(' ').toLower();
}

// A null string would be saved as NULL, which the columns refuse.
QString text(const QString &value) {
    return value.isNull() ? QString("") : value;
}

// LIKE's wildcards, escaped, so a search for "100%" means those characters.
QString likePattern(const QString &search) {
    QString escaped = search.toLower();
    escaped.replace('\\', "\\\\").replace('%', "\\%").replace('_', "\\_");
    return '%' + escaped + '%';
}

// What the tables look like, a step for each change ever made to them. A
// step takes a store one version up and is never edited once released: the
// next change is the next step. The file says which version it is at, in
// SQLite's user_version.
const QList<QStringList> &migrations() {
    static const QList<QStringList> steps{
        {
            "CREATE TABLE IF NOT EXISTS items ("
            "id TEXT PRIMARY KEY, kind TEXT NOT NULL, source TEXT NOT NULL, title TEXT NOT NULL, "
            "url TEXT NOT NULL, time INTEGER NOT NULL, extra TEXT NOT NULL, haystack TEXT NOT NULL, "
            "read INTEGER NOT NULL DEFAULT 0)",
            "CREATE INDEX IF NOT EXISTS items_by_kind ON items (kind, time DESC)",
            "CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT NOT NULL)",
        },
    };
    return steps;
}

} // namespace

Store::Store(const QString &path) : m_connection(QUuid::createUuid().toString(QUuid::WithoutBraces)) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_connection);
    db.setDatabaseName(path);
    if (!db.open()) {
        m_error = db.lastError().text();
        return;
    }
    // WAL lets a second process read while this one writes, which the
    // background fetch will need.
    run("PRAGMA journal_mode = WAL");
    run("PRAGMA synchronous = NORMAL");
    // And the window waits its turn, rather than fail, while that fetch writes.
    run("PRAGMA busy_timeout = 5000");
    migrate();
}

// Brings the tables up to this version's, a step at a time, each step whole
// or not at all. A store from a newer SecOps is left exactly as it is: this
// run keeps what it fetches in memory, and says that nothing is saved.
void Store::migrate() {
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    const int known = int(migrations().size());
    int found = 0;
    {
        QSqlQuery asked(db);
        if (asked.exec("PRAGMA user_version") && asked.next())
            found = asked.value(0).toInt();
    }
    if (found > known) {
        m_error = QString("it was written by a newer SecOps (store version %1, this one reads up to %2)").arg(found).arg(known);
        db.close();
        db.setDatabaseName(":memory:");
        if (!db.open())
            return;
        found = 0;
    }
    for (int version = found; version < known; ++version) {
        db.transaction();
        bool done = true;
        for (const QString &statement : migrations().at(version))
            done = done && run(statement);
        done = done && run(QString("PRAGMA user_version = %1").arg(version + 1));
        if (!done || !db.commit()) {
            db.rollback();
            return;
        }
    }
}

Store::~Store() {
    // The connection can only be removed once no QSqlDatabase refers to it.
    QSqlDatabase::database(m_connection, false).close();
    QSqlDatabase::removeDatabase(m_connection);
}

QString Store::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/secops.db";
}

bool Store::run(const QString &sql) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    if (query.exec(sql))
        return true;
    m_error = query.lastError().text();
    return false;
}

QStringList Store::save(const QList<Item> &items) {
    QStringList added;
    if (items.isEmpty())
        return added;
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    db.transaction();
    QSqlQuery known(db);
    known.prepare("SELECT 1 FROM items WHERE id = ?");
    QSqlQuery query(db);
    query.prepare("INSERT INTO items (id, kind, source, title, url, time, extra, haystack) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?) "
                  "ON CONFLICT (id) DO UPDATE SET kind = excluded.kind, source = excluded.source, "
                  "title = excluded.title, url = excluded.url, time = excluded.time, "
                  "extra = excluded.extra, haystack = excluded.haystack");
    for (const Item &item : items) {
        known.addBindValue(text(item.id));
        if (known.exec() && !known.next() && !added.contains(item.id))
            added << item.id;
        known.finish();
        query.addBindValue(text(item.id));
        query.addBindValue(text(item.kind));
        query.addBindValue(text(item.source));
        query.addBindValue(text(item.title));
        query.addBindValue(text(item.url));
        query.addBindValue(item.time);
        query.addBindValue(QString::fromUtf8(QJsonDocument(item.extra).toJson(QJsonDocument::Compact)));
        query.addBindValue(text(haystack(item)));
        if (!query.exec())
            m_error = query.lastError().text();
    }
    db.commit();
    return added;
}

QList<Item> Store::items(const QString &kind, qint64 since, const QString &search) const {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    if (search.trimmed().isEmpty()) {
        query.prepare("SELECT id, source, title, url, time, extra, read FROM items "
                      "WHERE kind = ? AND time >= ? ORDER BY time DESC, id");
        query.addBindValue(kind);
        query.addBindValue(since);
    } else {
        query.prepare("SELECT id, source, title, url, time, extra, read FROM items "
                      "WHERE kind = ? AND haystack LIKE ? ESCAPE '\\' ORDER BY time DESC, id");
        query.addBindValue(kind);
        query.addBindValue(likePattern(search.trimmed()));
    }
    QList<Item> found;
    if (!query.exec())
        return found;
    while (query.next()) {
        Item item;
        item.id = query.value(0).toString();
        item.kind = kind;
        item.source = query.value(1).toString();
        item.title = query.value(2).toString();
        item.url = query.value(3).toString();
        item.time = query.value(4).toLongLong();
        item.extra = QJsonDocument::fromJson(query.value(5).toString().toUtf8()).object();
        item.read = query.value(6).toBool();
        found << item;
    }
    return found;
}

int Store::count(const QString &kind, qint64 since) const {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("SELECT COUNT(*) FROM items WHERE kind = ? AND time >= ?");
    query.addBindValue(kind);
    query.addBindValue(since);
    return query.exec() && query.next() ? query.value(0).toInt() : 0;
}

void Store::setRead(const QStringList &ids, bool read) {
    if (ids.isEmpty())
        return;
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    db.transaction();
    QSqlQuery query(db);
    query.prepare("UPDATE items SET read = ? WHERE id = ?");
    for (const QString &id : ids) {
        query.addBindValue(read ? 1 : 0);
        query.addBindValue(id);
        query.exec();
    }
    db.commit();
}

void Store::removeOlder(const QString &kind, qint64 before) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("DELETE FROM items WHERE kind = ? AND time < ?");
    query.addBindValue(kind);
    query.addBindValue(before);
    query.exec();
}

void Store::removeAllBut(const QString &kind, const QStringList &keep) {
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    db.transaction();
    QSqlQuery select(db);
    select.prepare("SELECT id FROM items WHERE kind = ?");
    select.addBindValue(kind);
    QStringList gone;
    const QSet<QString> kept(keep.begin(), keep.end());
    if (select.exec())
        while (select.next())
            if (!kept.contains(select.value(0).toString()))
                gone << select.value(0).toString();
    QSqlQuery remove(db);
    remove.prepare("DELETE FROM items WHERE id = ?");
    for (const QString &id : gone) {
        remove.addBindValue(id);
        remove.exec();
    }
    db.commit();
}

void Store::prefixIds(const QString &kind, const QString &source, const QString &prefix) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    // One that would take an id already there stays as it is.
    query.prepare("UPDATE OR IGNORE items SET id = ? || id "
                  "WHERE kind = ? AND source = ? AND substr(id, 1, length(?)) <> ?");
    query.addBindValue(prefix);
    query.addBindValue(kind);
    query.addBindValue(source);
    query.addBindValue(prefix);
    query.addBindValue(prefix);
    query.exec();
}

void Store::removeByIdPrefix(const QString &prefix) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("DELETE FROM items WHERE substr(id, 1, length(?)) = ?");
    query.addBindValue(prefix);
    query.addBindValue(prefix);
    query.exec();
}

QString Store::value(const QString &key, const QString &fallback) const {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("SELECT value FROM settings WHERE key = ?");
    query.addBindValue(key);
    return query.exec() && query.next() ? query.value(0).toString() : fallback;
}

void Store::setValue(const QString &key, const QString &value) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("INSERT INTO settings (key, value) VALUES (?, ?) "
                  "ON CONFLICT (key) DO UPDATE SET value = excluded.value");
    query.addBindValue(key);
    query.addBindValue(value);
    query.exec();
}

void Store::removeValue(const QString &key) {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("DELETE FROM settings WHERE key = ?");
    query.addBindValue(key);
    query.exec();
}

QStringList Store::keys(const QString &prefix) const {
    QSqlQuery query(QSqlDatabase::database(m_connection));
    query.prepare("SELECT key FROM settings WHERE substr(key, 1, length(?)) = ? ORDER BY key");
    query.addBindValue(prefix);
    query.addBindValue(prefix);
    QStringList found;
    if (query.exec())
        while (query.next())
            found << query.value(0).toString();
    return found;
}

QStringList Store::list(const QString &key, const QStringList &fallback) const {
    const QString stored = value(key, QString());
    if (stored.isNull())
        return fallback;
    QStringList values;
    for (const QJsonValue &entry : QJsonDocument::fromJson(stored.toUtf8()).array())
        values << entry.toString();
    return values;
}

void Store::setList(const QString &key, const QStringList &values) {
    setValue(key, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(values)).toJson(QJsonDocument::Compact)));
}
