#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

// The way into Help from any app: UI.Help.open("using/displays#night-light")
// opens that page in the Help app, or on help.vergos.example on a PC without it
// (data/open-help). It also starts Show me, which opens an app or a page of
// Settings and points at a control (ShowMe.qml).
class Help : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // What F1 opens in this app (AppWindow): its own guide, or Help's first
    // page for an app that has none.
    Q_PROPERTY(QString page READ page CONSTANT)

public:
    explicit Help(QObject *parent = nullptr);

    QString page() const;

    // An article, with "#section" or without, or "page:<id>" for whatever
    // Help says about a page of Settings. Empty opens Help's first page.
    Q_INVOKABLE void open(const QString &article = {}) const;
    // Whether the Help app is here, and not only the site.
    Q_INVOKABLE bool installed() const;

    // Where a topic's control is, from Help's showme.json: page and setting,
    // or app and target, and say. Empty when there is nothing to point at.
    Q_INVOKABLE QVariantMap entry(const QString &topic) const;
    // Opens the window the topic's control is in and points at it.
    Q_INVOKABLE void showMe(const QString &topic) const;
    // A page of Settings, or one of our apps by its desktop file's name.
    Q_INVOKABLE void openPage(const QString &page) const;
    Q_INVOKABLE void openApp(const QString &app) const;
    // An app's name in the display language and its icon; empty for one that
    // is not installed.
    Q_INVOKABLE QString appName(const QString &app) const;
    Q_INVOKABLE QString appIcon(const QString &app) const;

    static QString pageOf(const QString &desktopFileName);
};
