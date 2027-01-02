#pragma once

#include "photosource.h"

#include <QImage>
#include <QPointer>

#include <functional>

class KJob;
namespace KIO
{
class ListJob;
}

// The pictures on a phone, a camera or a card that aren't on this PC yet,
// and bringing the ticked ones over. A copy counts once the file on this
// PC's own drive has been read back and matches what came from the device;
// only then, and only if asked, is the one on the device deleted.
class Importer : public PhotoSource
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY deviceChanged)
    Q_PROPERTY(QString name READ name NOTIFY deviceChanged)
    // "looking", "ready", "copying" or "failed"
    Q_PROPERTY(QString stage READ stage NOTIFY stageChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stageChanged)
    // On this PC already.
    Q_PROPERTY(int known READ known NOTIFY stageChanged)
    Q_PROPERTY(bool films READ films NOTIFY stageChanged)
    Q_PROPERTY(int done READ done NOTIFY progressed)
    Q_PROPERTY(int wanted READ wanted NOTIFY progressed)
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    Q_PROPERTY(QString folderText READ folderText NOTIFY folderChanged)
    Q_PROPERTY(bool canDelete READ canDelete NOTIFY stageChanged)

public:
    explicit Importer(QObject *parent = nullptr);
    ~Importer() override;

    QString device() const { return m_device; }
    void setDevice(const QString &device);
    QString name() const { return m_name; }
    QString stage() const { return m_stage; }
    QString problem() const { return m_problem; }
    int known() const { return m_known; }
    bool films() const { return m_films; }
    int done() const { return m_done; }
    int wanted() const { return int(m_queue.size()) + m_done; }
    bool busy() const override { return m_stage == QLatin1String("looking") || m_stage == QLatin1String("copying"); }
    QString folder() const;
    QString folderText() const;
    bool canDelete() const { return m_canDelete; }

    Q_INVOKABLE void look();
    Q_INVOKABLE void chooseFolder(const QUrl &folder);
    // Copies what is ticked.
    Q_INVOKABLE void start(bool deleteAfter);
    Q_INVOKABLE void stop();

    // Serves tiles for pictures on a phone, one at a time.
    static void fetchThumbnail(const QString &address, std::function<void(const QImage &)> done);

Q_SIGNALS:
    void deviceChanged();
    void stageChanged();
    void folderChanged();
    void progressed();
    // What came of it, in words. `left` are ones still on the device that
    // were to be deleted.
    void finished(int copied, int failed, int left, const QString &problem, const QStringList &paths);

private:
    struct Found {
        QUrl url;
        qint64 bytes = 0;
        qint64 changed = 0;
    };
    void setStage(const QString &stage, const QString &problem = {});
    void located(const QString &address);
    void listRemote(const QList<QUrl> &roots);
    void sortOut(const QList<Found> &found);
    void next();
    void copied(const Photo &photo, const QString &path);
    void failedOne(const QString &problem);
    void finish();

    QString m_device;
    QString m_name;
    QString m_address;
    QString m_stage;
    QString m_problem;
    QString m_folder;
    int m_known = 0;
    bool m_films = false;
    bool m_canDelete = true;
    int m_turn = 0;
    int m_listing = 0;
    QList<Found> m_listed;

    QList<Photo> m_queue;
    int m_done = 0;
    int m_failed = 0;
    int m_left = 0;
    bool m_deleteAfter = false;
    bool m_stopping = false;
    QStringList m_paths;
    QStringList m_gone;
    QString m_firstProblem;
    QPointer<KJob> m_job;
};
