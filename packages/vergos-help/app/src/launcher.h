#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QString>

class QQuickItem;

// Opens Settings, our other apps and the browser from Help, handing over the
// right to come to the front so a window already open is raised too.
class Launcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // `from` is the button pressed, whose window has the click.
    Q_INVOKABLE void openPage(const QString &page, QQuickItem *from);
    Q_INVOKABLE void openApp(const QString &desktopId, QQuickItem *from);
    // Points at the control on the page, or in the app.
    Q_INVOKABLE void show(const QString &topic, const QString &page, const QString &desktopId, QQuickItem *from);
    Q_INVOKABLE void openLink(const QString &address, QQuickItem *from);
    // Whether that button would do anything on this PC.
    Q_INVOKABLE bool canOpen(const QString &page, const QString &desktopId) const;
    // The app's name in the person's language.
    Q_INVOKABLE QString appName(const QString &desktopId) const;
    // The sections of a guide Show me works for: the heading as it is in the
    // copy shown ("" for the text before the first) to the topic's id.
    Q_INVOKABLE QVariantMap sections(const QString &article);
    // Show me for one topic, wherever it leads (showme.json).
    Q_INVOKABLE void showTopic(const QString &topic, QQuickItem *from);

private:
    QVariantMap showable(const QString &topic);
    void run(const QString &program, const QStringList &arguments, QQuickItem *from);

    QHash<QString, QVariant> m_showable;
    bool m_read = false;
};
