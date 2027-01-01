#include "items.h"

#include <QSet>

using namespace Qt::StringLiterals;

namespace
{
QString idOf(const QVariantMap &item)
{
    return item.value(u"id"_s).toString();
}
}

QVariant Items::data(const QModelIndex &index, int role) const
{
    return role == EntryRole && index.isValid() && index.row() < count() ? QVariant(m_items.at(index.row())) : QVariant();
}

int Items::rowOf(const QString &id) const
{
    for (int i = 0; i < count(); ++i) {
        if (idOf(m_items.at(i)) == id) {
            return i;
        }
    }
    return -1;
}

void Items::set(const QList<QVariantMap> &items)
{
    const int before = count();
    QSet<QString> wanted;
    for (const QVariantMap &item : items) {
        wanted.insert(idOf(item));
    }
    for (int i = count() - 1; i >= 0; --i) {
        if (!wanted.contains(idOf(m_items.at(i)))) {
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
        }
    }
    QSet<QString> here;
    for (const QVariantMap &item : std::as_const(m_items)) {
        here.insert(idOf(item));
    }
    for (int i = 0; i < items.size(); ++i) {
        const QString id = idOf(items.at(i));
        if (i < count() && idOf(m_items.at(i)) == id) {
            if (m_items.at(i) != items.at(i)) {
                m_items[i] = items.at(i);
                Q_EMIT dataChanged(index(i), index(i));
            }
            continue;
        }
        const int from = here.contains(id) ? rowOf(id) : -1;
        if (from > i) {
            beginMoveRows({}, from, from, {}, i);
            m_items.move(from, i);
            endMoveRows();
            if (m_items.at(i) != items.at(i)) {
                m_items[i] = items.at(i);
                Q_EMIT dataChanged(index(i), index(i));
            }
        } else {
            beginInsertRows({}, i, i);
            m_items.insert(i, items.at(i));
            endInsertRows();
        }
    }
    if (before != count()) {
        Q_EMIT countChanged();
    }
}
