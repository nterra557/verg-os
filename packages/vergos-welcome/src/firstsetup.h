#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVariantMap>

class QProcess;

// Hardware check and optional apps for the first-run wizard. Detection is
// local; installing goes through pkexec and the root helper.
class FirstSetup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString progressText READ progressText NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool chromeInstalled READ chromeInstalled NOTIFY changed)
    Q_PROPERTY(bool operaInstalled READ operaInstalled NOTIFY changed)

public:
    explicit FirstSetup(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    bool online() const { return m_online; }
    QString error() const { return m_error; }
    QString progressText() const { return m_progressText; }
    int progress() const { return m_progress; }
    QVariantList items() const { return m_items; }
    bool chromeInstalled() const { return m_chrome; }
    bool operaInstalled() const { return m_opera; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install(bool drivers, bool libreoffice, bool multimedia, bool chrome, bool opera);

Q_SIGNALS:
    void changed();
    void finished(bool ok);

private:
    void applyDetect(const QByteArray &json);

    bool m_busy = false;
    bool m_online = false;
    QString m_error;
    QString m_progressText;
    int m_progress = 0;
    QVariantList m_items;
    bool m_chrome = false;
    bool m_opera = false;
    QProcess *m_process = nullptr;
};
