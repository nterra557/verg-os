#pragma once

#include <QAbstractListModel>
#include <QVariantMap>

// A list of maps, each with its own "id". Given a new list it works out
// what came, went and moved, so rows slide to their places and the list
// keeps its scroll position instead of starting over.
class Items : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { EntryRole = Qt::UserRole + 1 };

    using QAbstractListModel::QAbstractListModel;

    int count() const { return int(m_items.size()); }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{EntryRole, "entry"}}; }

    void set(const QList<QVariantMap> &items);

    Q_INVOKABLE QVariantMap at(int row) const { return m_items.value(row); }
    Q_INVOKABLE int rowOf(const QString &id) const;

Q_SIGNALS:
    void countChanged();

private:
    QList<QVariantMap> m_items;
};
