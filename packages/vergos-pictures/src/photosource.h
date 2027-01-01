#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QUrl>

// One picture in a list: what the grid needs to place it and what its tile
// shows, all known without opening the file again.
struct Photo {
    Q_GADGET
    QML_VALUE_TYPE(photo)
    Q_PROPERTY(QString path MEMBER path)
    Q_PROPERTY(QUrl url READ url)
    Q_PROPERTY(QString name READ name)
    Q_PROPERTY(QString thumb READ thumb)
    Q_PROPERTY(QString full READ full)
    Q_PROPERTY(bool favourite MEMBER favourite)
    Q_PROPERTY(bool film MEMBER film)
    Q_PROPERTY(bool valid READ valid)

public:
    // A path, or the whole address of a picture on a phone.
    QString path;
    // When it was taken, or last changed if it doesn't say, in milliseconds.
    qint64 taken = 0;
    // The file's own date and size, which say whether it has changed.
    qint64 stamp = 0;
    qint64 bytes = 0;
    int width = 0;
    int height = 0;
    bool favourite = false;
    bool film = false;
    QString imported;

    bool valid() const { return !path.isEmpty(); }
    QUrl url() const;
    QString name() const;
    // Addresses for the picture providers. They change with the file.
    QString thumb() const;
    QString full() const;
    double shape() const { return width > 0 && height > 0 ? qBound(0.25, double(width) / height, 5.0) : 4.0 / 3.0; }
    bool operator==(const Photo &other) const = default;
};

// A list of pictures the grid, the strip and the arrow keys work on, and
// which of them are ticked.
class PhotoSource : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by the app")

    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Goes up with every change, for bindings on at() and isSelected().
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(int selectionRevision READ selectionRevision NOTIFY selectionChanged)

public:
    explicit PhotoSource(QObject *parent = nullptr);

    int count() const { return int(m_photos.size()); }
    virtual bool busy() const { return false; }
    int revision() const { return m_revision; }
    int selectedCount() const { return int(m_selected.size()); }
    int selectionRevision() const { return m_selectionRevision; }
    const QList<Photo> &photos() const { return m_photos; }

    Q_INVOKABLE Photo at(int index) const;
    Q_INVOKABLE int indexOf(const QString &path) const;

    Q_INVOKABLE bool isSelected(int index) const;
    Q_INVOKABLE void toggle(int index);
    Q_INVOKABLE void select(int index, bool on);
    // From the last one ticked to this one, as Shift does.
    Q_INVOKABLE void selectTo(int index);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QStringList selectedPaths() const;

Q_SIGNALS:
    void changed();
    void busyChanged();
    void selectionChanged();

protected:
    void setPhotos(const QList<Photo> &photos);
    // The same pictures in the same places, with something about one changed.
    void setPhoto(int index, const Photo &photo);

private:
    void selectionMoved();

    QList<Photo> m_photos;
    mutable QHash<QString, int> m_places;
    mutable bool m_placesFresh = false;
    QSet<QString> m_selected;
    int m_anchor = -1;
    int m_revision = 0;
    int m_selectionRevision = 0;
};
