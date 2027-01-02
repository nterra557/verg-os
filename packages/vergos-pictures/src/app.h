#pragma once

#include "importer.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QThreadPool>
#include <QVariantMap>

#include <atomic>
#include <functional>

namespace Purpose
{
class AlternativesModel;
}

// What the windows ask for that isn't drawing: changing files, the bin,
// sharing, printing, and opening more windows.
class PicturesApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // The size of the picture rows, kept between runs.
    Q_PROPERTY(qreal rowHeight READ rowHeight WRITE setRowHeight NOTIFY rowHeightChanged)
    // Something the app is writing now.
    Q_PROPERTY(bool working READ working NOTIFY workingChanged)

public:
    explicit PicturesApp(QObject *parent);
    ~PicturesApp() override;
    static PicturesApp *instance();
    static PicturesApp *create(QQmlEngine *, QJSEngine *);

    void setEngine(QQmlEngine *engine) { m_engine = engine; }
    Q_INVOKABLE void handle(const QStringList &arguments, const QString &workingDirectory);
    void closeWindows();

    qreal rowHeight() const { return m_rowHeight; }
    void setRowHeight(qreal height);
    bool working() const { return m_working > 0; }

    // Everything the details panel shows, in words; ready() brings it.
    Q_INVOKABLE void askDetails(const QString &path);
    Q_INVOKABLE void rotate(const QStringList &paths);
    Q_INVOKABLE void setFavourite(const QStringList &paths, bool on);
    Q_INVOKABLE void moveToBin(const QStringList &paths);
    Q_INVOKABLE void undoBin();
    Q_INVOKABLE void removeLocation(const QString &path);
    Q_INVOKABLE void copyTo(const QStringList &paths, const QUrl &folder);
    Q_INVOKABLE void copyToClipboard(const QStringList &paths);
    Q_INVOKABLE void showInFiles(const QString &path);
    Q_INVOKABLE void resize(const QString &path, int width, int height);
    Q_INVOKABLE void print(const QStringList &paths, QQuickWindow *window);
    Q_INVOKABLE bool canEdit(const QString &path) const;

    Q_INVOKABLE QVariantList shareTargets(const QStringList &paths);
    Q_INVOKABLE void share(int target);

    // What is on a plugged in device. Kept while it is plugged in, so a copy
    // under way goes on whatever the window shows.
    Q_INVOKABLE Importer *importer(const QString &device);

Q_SIGNALS:
    void rowHeightChanged();
    void workingChanged();
    void detailsReady(const QString &path, const QVariantMap &details);
    // A short note for the window in front, with Undo when it can be.
    void note(const QString &text, bool undo);

private:
    void devicesChanged();
    void openWindow(const QVariantMap &start);
    void inBackground(std::function<QString()> work, const QStringList &paths);
    void fillThumbnails();

    QPointer<QQmlEngine> m_engine;
    QList<QPointer<QQuickWindow>> m_windows;
    QThreadPool m_pool;
    QThreadPool m_filler;
    std::atomic_bool m_stop = false;
    std::atomic_int m_fillTurn = 0;
    int m_working = 0;
    qreal m_rowHeight = 178;
    QHash<QString, QPointer<Importer>> m_importers;
    QList<QPair<QString, QString>> m_binned;
    Purpose::AlternativesModel *m_share = nullptr;
};
