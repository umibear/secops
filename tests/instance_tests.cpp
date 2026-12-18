#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <thread>

#include "instance.h"

class InstanceTests : public QObject {
    Q_OBJECT

private slots:
    void eachStoreHasItsOwnSocket() {
        const QString one = Instance::socketPath("/data/one/secops.db");
        QCOMPARE(one, Instance::socketPath("/data/one/secops.db"));
        QVERIFY(one != Instance::socketPath("/data/two/secops.db"));
        QVERIFY(QFileInfo(one).fileName().startsWith("secops-"));
        // A socket's path may be 107 bytes and no more.
        QVERIFY(QFileInfo(one).fileName().size() < 30);
    }

    void aSecondStartBringsTheFirstForward() {
        QTemporaryDir dir;
        const QString socket = dir.filePath("s");
        // Nobody is there yet.
        QVERIFY(!Instance::hand(socket, "token", 100));

        Instance first(socket);
        QVERIFY(first.listen());
        QSignalSpy asked(&first, &Instance::asked);
        // The second start is another process; here, another thread, while
        // this one runs the window's event loop.
        bool taken = false;
        std::thread second([&] { taken = Instance::hand(socket, "wayland-token-1", 2000); });
        QTRY_COMPARE(asked.count(), 1);
        second.join();
        QVERIFY(taken);
        QCOMPARE(asked.first().first().toString(), QString("wayland-token-1"));

        // With no token to hand over it is still asked, and what could not
        // be a token is dropped from one.
        std::thread third([&] { taken = Instance::hand(socket, {}, 2000); });
        QTRY_COMPARE(asked.count(), 2);
        third.join();
        QVERIFY(taken);
        QCOMPARE(asked.at(1).first().toString(), QString());
        std::thread fourth([&] { taken = Instance::hand(socket, QString("a b\tc\x01") + QString(600, 'x'), 2000); });
        QTRY_COMPARE(asked.count(), 3);
        fourth.join();
        QVERIFY(taken);
        const QString cleaned = asked.at(2).first().toString();
        QVERIFY(cleaned.startsWith("abcxxx"));
        QVERIFY(cleaned.size() <= 256);
    }

    void listensOverWhatADeadWindowLeft() {
        QTemporaryDir dir;
        const QString socket = dir.filePath("s");
        {
            Instance died(socket);
            QVERIFY(died.listen());
        }
        // Something sits where the socket goes, and nobody answers there.
        QFile left(socket);
        QVERIFY(left.open(QIODevice::WriteOnly));
        left.close();
        QVERIFY(!Instance::hand(socket, "token", 100));
        Instance next(socket);
        QVERIFY(next.listen());
        QSignalSpy asked(&next, &Instance::asked);
        bool taken = false;
        std::thread second([&] { taken = Instance::hand(socket, "t", 2000); });
        QTRY_COMPARE(asked.count(), 1);
        second.join();
        QVERIFY(taken);
    }

    void aWindowThatDoesNotAnswerHasNotTakenIt() {
        QTemporaryDir dir;
        const QString socket = dir.filePath("s");
        // Listening, and never reading what arrives.
        QLocalServer hung;
        QVERIFY(hung.listen(socket));
        bool taken = true;
        std::thread second([&] { taken = Instance::hand(socket, "t", 200); });
        second.join();
        QVERIFY(!taken);
    }
};

QTEST_MAIN(InstanceTests)
#include "instance_tests.moc"
