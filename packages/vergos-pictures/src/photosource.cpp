#include "photosource.h"

QUrl Photo::url() const
{
    return path.contains(QLatin1String(":/")) && !path.startsWith(QLatin1Char('/')) ? QUrl(path) : QUrl::fromLocalFile(path);
}

QString Photo::name() const
{
    return url().fileName();
}

QString Photo::thumb() const
{
    return path.isEmpty() ? QString()
                          : QStringLiteral("image://thumb/%1/%2").arg(stamp).arg(QString::fromLatin1(QUrl::toPercentEncoding(path)));
}

QString Photo::full() const
{
    return path.isEmpty() ? QString()
                          : QStringLiteral("image://picture/%1/%2").arg(stamp).arg(QString::fromLatin1(QUrl::toPercentEncoding(path)));
}

PhotoSource::PhotoSource(QObject *parent)
    : QObject(parent)
{
}

Photo PhotoSource::at(int index) const
{
    return index >= 0 && index < m_photos.size() ? m_photos.at(index) : Photo();
}

int PhotoSource::indexOf(const QString &path) const
{
    if (!m_placesFresh) {
        m_places.clear();
        m_places.reserve(m_photos.size());
        for (int i = 0; i < m_photos.size(); ++i) {
            m_places.insert(m_photos.at(i).path, i);
        }
        m_placesFresh = true;
    }
    return m_places.value(path, -1);
}

bool PhotoSource::isSelected(int index) const
{
    return index >= 0 && index < m_photos.size() && m_selected.contains(m_photos.at(index).path);
}

void PhotoSource::toggle(int index)
{
    select(index, !isSelected(index));
}

void PhotoSource::select(int index, bool on)
{
    if (index < 0 || index >= m_photos.size()) {
        return;
    }
    if (on) {
        m_selected.insert(m_photos.at(index).path);
    } else {
        m_selected.remove(m_photos.at(index).path);
    }
    m_anchor = index;
    selectionMoved();
}

void PhotoSource::selectTo(int index)
{
    if (index < 0 || index >= m_photos.size()) {
        return;
    }
    const int from = m_anchor >= 0 && m_anchor < m_photos.size() ? m_anchor : index;
    for (int i = std::min(from, index); i <= std::max(from, index); ++i) {
        m_selected.insert(m_photos.at(i).path);
    }
    selectionMoved();
}

void PhotoSource::selectAll()
{
    for (const Photo &photo : std::as_const(m_photos)) {
        m_selected.insert(photo.path);
    }
    selectionMoved();
}

void PhotoSource::clearSelection()
{
    m_anchor = -1;
    if (!m_selected.isEmpty()) {
        m_selected.clear();
        selectionMoved();
    }
}

QStringList PhotoSource::selectedPaths() const
{
    QStringList paths;
    for (const Photo &photo : m_photos) {
        if (m_selected.contains(photo.path)) {
            paths.append(photo.path);
        }
    }
    return paths;
}

void PhotoSource::setPhotos(const QList<Photo> &photos)
{
    if (photos == m_photos) {
        return;
    }
    m_photos = photos;
    m_placesFresh = false;
    ++m_revision;
    m_anchor = -1;
    // Something ticked may have gone.
    const qsizetype before = m_selected.size();
    if (before > 0) {
        QSet<QString> still;
        for (const Photo &photo : std::as_const(m_photos)) {
            if (m_selected.contains(photo.path)) {
                still.insert(photo.path);
            }
        }
        m_selected = still;
    }
    Q_EMIT changed();
    if (m_selected.size() != before) {
        selectionMoved();
    }
}

void PhotoSource::setPhoto(int index, const Photo &photo)
{
    if (index < 0 || index >= m_photos.size() || m_photos.at(index) == photo) {
        return;
    }
    m_photos[index] = photo;
    ++m_revision;
    Q_EMIT changed();
}

void PhotoSource::selectionMoved()
{
    ++m_selectionRevision;
    Q_EMIT selectionChanged();
}
