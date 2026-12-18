#include "rowmodel.h"

#include <QSet>

int RowModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant RowModel::data(const QModelIndex &index, int role) const {
    if (role != RowRole || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    return QVariant::fromValue(m_rows.at(index.row()));
}

QHash<int, QByteArray> RowModel::roleNames() const {
    return {{RowRole, "row"}};
}

Row RowModel::get(int index) const {
    return index >= 0 && index < m_rows.size() ? m_rows.at(index) : Row();
}

int RowModel::indexOf(const QString &key) const {
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).key == key)
            return i;
    return -1;
}

void RowModel::setRows(const QList<Row> &rows) {
    const int before = m_rows.size();
    QSet<QString> wanted;
    for (const Row &row : rows)
        wanted.insert(row.key);

    // Take out what is gone, a run at a time, from the end so indexes hold.
    for (int last = m_rows.size() - 1; last >= 0; --last) {
        if (wanted.contains(m_rows.at(last).key))
            continue;
        int first = last;
        while (first > 0 && !wanted.contains(m_rows.at(first - 1).key))
            --first;
        beginRemoveRows({}, first, last);
        m_rows.remove(first, last - first + 1);
        endRemoveRows();
        last = first;
    }

    // What stayed must come in the new order too, or this is another list:
    // then say so, rather than describe it as a string of moves. Keys that
    // repeat would never line up, and end here as well.
    int at = 0;
    for (const Row &row : rows)
        if (at < m_rows.size() && m_rows.at(at).key == row.key)
            ++at;
    if (at != m_rows.size() || wanted.size() != rows.size() || m_rows.isEmpty()) {
        beginResetModel();
        m_rows = rows;
        endResetModel();
        if (m_rows.size() != before)
            emit countChanged();
        return;
    }

    // Put in what is new, a run at a time, and refresh what changed in place.
    for (int i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows.at(i).key == rows.at(i).key) {
            if (m_rows.at(i) != rows.at(i)) {
                m_rows[i] = rows.at(i);
                emit dataChanged(index(i), index(i), {RowRole});
            }
            continue;
        }
        int last = i;
        while (last + 1 < rows.size()
               && (i >= m_rows.size() || rows.at(last + 1).key != m_rows.at(i).key))
            ++last;
        beginInsertRows({}, i, last);
        for (int j = i; j <= last; ++j)
            m_rows.insert(j, rows.at(j));
        endInsertRows();
        i = last;
    }
    if (m_rows.size() != before)
        emit countChanged();
}
