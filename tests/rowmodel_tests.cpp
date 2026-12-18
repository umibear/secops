#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QtTest>

#include "rowmodel.h"

namespace {

QList<Row> rows(const QStringList &keys, const QString &read = {}) {
    QList<Row> list;
    for (const QString &key : keys)
        list << Row{.key = key, .read = read.contains(key)};
    return list;
}

QStringList keys(const RowModel &model) {
    QStringList list;
    for (const Row &row : model.rows())
        list << row.key;
    return list;
}

} // namespace

class RowModelTests : public QObject {
    Q_OBJECT

private slots:
    void handsEachRowToQmlWhole() {
        RowModel model;
        model.setRows(rows({"a", "b"}));
        QCOMPARE(model.roleNames().value(RowModel::RowRole), QByteArray("row"));
        QCOMPARE(model.data(model.index(1), RowModel::RowRole).value<Row>().key, QString("b"));
        QCOMPARE(model.get(0).key, QString("a"));
        QCOMPARE(model.get(5), Row());
        QCOMPARE(model.indexOf("b"), 1);
        QCOMPARE(model.indexOf("z"), -1);
    }

    void aChangedRowIsRefreshedInPlace() {
        RowModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setRows(rows({"a", "b", "c"}));
        QSignalSpy changed(&model, &RowModel::dataChanged);
        QSignalSpy reset(&model, &RowModel::modelReset);
        QSignalSpy count(&model, &RowModel::countChanged);

        model.setRows(rows({"a", "b", "c"}, "b"));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toModelIndex().row(), 1);
        QCOMPARE(model.get(1).read, true);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(count.size(), 0);

        // The same rows again is no change at all.
        model.setRows(rows({"a", "b", "c"}, "b"));
        QCOMPARE(changed.size(), 1);
    }

    void newRowsGoInAndGoneRowsComeOutWithoutAReset() {
        RowModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setRows(rows({"b", "c", "e"}));
        QSignalSpy reset(&model, &RowModel::modelReset);
        QSignalSpy inserted(&model, &RowModel::rowsInserted);
        QSignalSpy removed(&model, &RowModel::rowsRemoved);
        QSignalSpy count(&model, &RowModel::countChanged);

        // Two at the top, as a fetch brings, one in the middle and one at the end.
        model.setRows(rows({"x", "y", "b", "c", "d", "e", "f"}));
        QCOMPARE(keys(model), (QStringList{"x", "y", "b", "c", "d", "e", "f"}));
        QCOMPARE(inserted.size(), 3);
        QCOMPARE(inserted.first().at(1).toInt(), 0);
        QCOMPARE(inserted.first().at(2).toInt(), 1);
        QCOMPARE(count.size(), 1);

        // A group folds: its children in the middle go, in one run.
        model.setRows(rows({"x", "y", "e", "f"}));
        QCOMPARE(keys(model), (QStringList{"x", "y", "e", "f"}));
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(1).toInt(), 2);
        QCOMPARE(removed.first().at(2).toInt(), 4);

        // Some go, some come, one changes, all at once.
        model.setRows(rows({"w", "x", "e", "g"}, "e"));
        QCOMPARE(keys(model), (QStringList{"w", "x", "e", "g"}));
        QCOMPARE(model.get(2).read, true);
        QCOMPARE(reset.size(), 0);
    }

    void anotherOrderIsAnotherList() {
        RowModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setRows(rows({"a", "b", "c"}));
        QSignalSpy reset(&model, &RowModel::modelReset);

        model.setRows(rows({"c", "a", "b"}));
        QCOMPARE(keys(model), (QStringList{"c", "a", "b"}));
        QCOMPARE(reset.size(), 1);

        // Nothing in common, and a first fill, are told the same way.
        model.setRows(rows({"x", "y"}));
        QCOMPARE(keys(model), (QStringList{"x", "y"}));
        model.setRows({});
        QCOMPARE(model.count(), 0);
        model.setRows(rows({"a"}));
        QCOMPARE(keys(model), QStringList{"a"});

        // A key that repeats cannot be merged; the rows are taken as given.
        model.setRows(rows({"a", "a", "b"}));
        QCOMPARE(keys(model), (QStringList{"a", "a", "b"}));
    }

    // The window reads a row's fields by name, and a name that is not one of
    // them would read as nothing there rather than fail.
    void theWindowReadsOnlyFieldsARowHas() {
        static const QRegularExpression read("\\brow\\.([A-Za-z_][A-Za-z0-9_]*)");
        int reads = 0;
        const QStringList files = QDir(":/").entryList({"*.qml"});
        for (const QString &file : files) {
            QFile source(":/" + file);
            QVERIFY(source.open(QIODevice::ReadOnly));
            auto found = read.globalMatch(QString::fromUtf8(source.readAll()));
            while (found.hasNext()) {
                const QByteArray field = found.next().captured(1).toUtf8();
                QVERIFY2(Row::staticMetaObject.indexOfProperty(field.constData()) >= 0,
                         qPrintable(file + " reads row." + field + ", which no row has"));
                ++reads;
            }
        }
        QVERIFY2(reads > 50, "the row delegates were not found among the resources");
    }
};

QTEST_MAIN(RowModelTests)
#include "rowmodel_tests.moc"
