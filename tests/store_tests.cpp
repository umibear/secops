#include <QTemporaryDir>
#include <QtTest>

#include "store.h"

namespace {

Item headline(const QString &id, qint64 time, const QString &title = "A headline") {
    Item item;
    item.id = id;
    item.kind = "news";
    item.source = "THN";
    item.title = title;
    item.url = id;
    item.time = time;
    return item;
}

} // namespace

class StoreTests : public QObject {
    Q_OBJECT

private slots:
    void keepsItemsBetweenRuns() {
        QTemporaryDir dir;
        {
            Store store(dir.filePath("nested/secops.db"));
            QVERIFY2(store.ok(), qPrintable(store.error()));
            Item item = headline("https://example.com/a", 100);
            item.extra = {{"cve", "CVE-2026-0001"}, {"ransom", true}};
            store.save({item, headline("https://example.com/b", 200)});
        }
        Store store(dir.filePath("nested/secops.db"));
        const QList<Item> items = store.items("news");
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].id, QString("https://example.com/b")); // newest first
        QCOMPARE(items[1].extra.value("cve").toString(), QString("CVE-2026-0001"));
        QCOMPARE(items[1].extra.value("ransom").toBool(), true);
        QVERIFY(store.items("kev").isEmpty());
    }

    void savingAgainKeepsWhatWasRead() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        store.save({headline("a", 100, "Old title"), headline("b", 200)});
        store.setRead({"a"}, true);

        store.save({headline("a", 100, "New title")});
        const QList<Item> items = store.items("news");
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[1].title, QString("New title"));
        QVERIFY(items[1].read);
        QVERIFY(!items[0].read);

        store.setRead({"a"}, false);
        QVERIFY(!store.items("news")[1].read);
    }

    void saysWhichItemsWereNew() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        Item a, b, c;
        a.id = "a";
        b.id = "b";
        c.id = "c";
        a.kind = b.kind = c.kind = "news";
        QCOMPARE(store.save({a, b}), (QStringList{"a", "b"}));
        // Known ones are refreshed and not new; one sent twice is new once.
        a.title = "changed";
        QCOMPARE(store.save({a, c, c}), QStringList{"c"});
        QCOMPARE(store.save({a, b, c}), QStringList());
        QCOMPARE(store.save({}), QStringList());
        QCOMPARE(store.items("news").size(), 3);
    }

    void savesAnItemWithNothingButItsId() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        Item bare;
        bare.id = "ctf:1";
        bare.kind = "ctf";
        store.save({bare});
        QVERIFY2(store.ok(), qPrintable(store.error()));
        QCOMPARE(store.items("ctf").size(), 1);
        QCOMPARE(store.items("ctf").first().title, QString(""));
    }

    void sinceLeavesOutTheOld() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        store.save({headline("a", 100), headline("b", 200), headline("c", 300)});
        QCOMPARE(store.items("news", 200).size(), 2);
        QCOMPARE(store.count("news"), 3);
        QCOMPARE(store.count("news", 250), 1);
    }

    void searchReachesTitlesAndExtraValuesOnly() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        Item kev = headline("kev:CVE-2026-0002", 100, "Command Injection Vulnerability");
        kev.kind = "kev";
        kev.extra = {{"vendor", "Fortinet"}, {"product", "FortiOS"}};
        Item other = headline("kev:CVE-2026-0003", 300, "50% of 100_000 routers");
        other.kind = "kev";
        other.extra = {{"vendor", "Cisco"}};
        store.save({kev, other});

        QCOMPARE(store.items("kev", 0, "fortios").size(), 1);
        QCOMPARE(store.items("kev", 0, "INJECTION").size(), 1);
        // A key of extra is not text to find, and a search ignores `since`.
        QCOMPARE(store.items("kev", 0, "vendor").size(), 0);
        QCOMPARE(store.items("kev", 200, "fortinet").size(), 1);
        // LIKE's wildcards are only characters here.
        QCOMPARE(store.items("kev", 0, "%").size(), 1);
        QCOMPARE(store.items("kev", 0, "100_000").size(), 1);
        QCOMPARE(store.items("kev", 0, "1000000").size(), 0);
        // A quote is only a character too.
        QCOMPARE(store.items("kev", 0, "' OR 1=1 --").size(), 0);
    }

    void removesTheOldAndTheGone() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        Item ctf = headline("ctf:1", 100);
        ctf.kind = "ctf";
        Item next = headline("ctf:2", 200);
        next.kind = "ctf";
        store.save({headline("a", 100), headline("b", 200), ctf, next});

        store.removeOlder("news", 150);
        QCOMPARE(store.items("news").size(), 1);
        QCOMPARE(store.items("ctf").size(), 2);

        store.removeAllBut("ctf", {"ctf:2"});
        QCOMPARE(store.items("ctf").size(), 1);
        QCOMPARE(store.items("ctf")[0].id, QString("ctf:2"));
        QCOMPARE(store.items("news").size(), 1);
    }

    void putsAPrefixBeforeTheIdsOfOneSource() {
        QTemporaryDir dir;
        Store store(dir.filePath("secops.db"));
        Item other = headline("https://b.example/1", 200);
        other.source = "TWO";
        Item post = headline("https://a.example/2", 300);
        post.kind = "oss";
        store.save({headline("https://a.example/1", 100), other, post});
        store.setRead({"https://a.example/1"}, true);

        store.prefixIds("news", "THN", "thn ");
        QCOMPARE(store.items("news")[1].id, QString("thn https://a.example/1"));
        // It is the row it was, and the others are as they were.
        QCOMPARE(store.items("news")[1].read, true);
        QCOMPARE(store.items("news")[0].id, QString("https://b.example/1"));
        QCOMPARE(store.items("oss")[0].id, QString("https://a.example/2"));

        // Once is enough: a second time changes nothing.
        store.prefixIds("news", "THN", "thn ");
        QCOMPARE(store.items("news")[1].id, QString("thn https://a.example/1"));
        QCOMPARE(store.items("news").size(), 2);
    }

    void keepsSettings() {
        QTemporaryDir dir;
        {
            Store store(dir.filePath("secops.db"));
            QCOMPARE(store.value("missing", "fallback"), QString("fallback"));
            QCOMPARE(store.list("topics", {"linux"}), QStringList{"linux"});
            store.setValue("etag:kev", "\"abc\"");
            store.setList("topics", {});
            store.setList("words", {"openssh", "it's"});
        }
        Store store(dir.filePath("secops.db"));
        QCOMPARE(store.value("etag:kev"), QString("\"abc\""));
        // An emptied list stays empty and does not come back as the fallback.
        QCOMPARE(store.list("topics", {"linux"}), QStringList());
        QCOMPARE(store.list("words"), (QStringList{"openssh", "it's"}));
    }
};

QTEST_MAIN(StoreTests)
#include "store_tests.moc"
