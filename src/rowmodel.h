#pragma once

#include <QAbstractListModel>
#include <QList>

#include "row.h"

// The rows of one list in the window. Each row has a key that no other row
// has, and is handed to QML whole as `row`. A new set of rows is merged
// into the old one by key, so a list keeps its place and its selection when a
// row is marked read or a fetch adds three more.
class RowModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { RowRole = Qt::UserRole + 1 };

    explicit RowModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_rows.size(); }
    const QList<Row> &rows() const { return m_rows; }
    void setRows(const QList<Row> &rows);

    // The row there, or one with no key when there is none.
    Q_INVOKABLE Row get(int index) const;
    Q_INVOKABLE int indexOf(const QString &key) const;

signals:
    void countChanged();

private:
    QList<Row> m_rows;
};
