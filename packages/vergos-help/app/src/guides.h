#pragma once

#include "markdown.h"

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// The guides that ship with Help: Markdown in one folder per subject, English
// at the top and one folder per language beside it, as help.vergos.example keeps
// them. Each article is shown in the person's language where it has been
// translated and in English otherwise. Nothing is read before it is asked
// for: a subject reads the first lines of its articles, and an article is
// read when it is opened.
class Guides : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // The folder the guides are shown from, "en" or "pt-br".
    // The window itself, by the language of its own words.
    Q_PROPERTY(bool windowRightToLeft READ windowRightToLeft CONSTANT)
    Q_PROPERTY(QString language READ language CONSTANT)

public:
    explicit Guides(QObject *parent = nullptr);
    static Guides *instance();
    static Guides *create(QQmlEngine *, QJSEngine *);

    // /usr/share/vergos-help, or VERGOS_HELP_DATA for the tests.
    static QString data();
    static const QStringList &subjectIds();

    // For the tests: another folder of guides, in these languages.
    Guides(const QString &root, const QStringList &languages);

    QString language() const { return m_folder.isEmpty() ? QStringLiteral("en") : m_folder; }

    // [{article, title, summary}] in the website's order.
    Q_INVOKABLE QVariantList articles(const QString &subject) const;
    // What an address names: "using/displays#night-light", the same page on
    // help.vergos.example, or a link as the guides write it ("/de/using/...").
    // {article, anchor}, with article empty for the front page and for
    // anything there is no guide for (known is false then).
    Q_INVOKABLE QVariantMap address(const QString &text) const;
    // {article, title, subject, rightToLeft, content}; empty when
    // there is no such guide.
    Q_INVOKABLE QVariantMap open(const QString &article) const;
    // The heading an address means in the copy shown. Links and addresses
    // can carry the English heading, or another language's: the headings
    // come in the same order in each, so the place in it is what counts.
    Q_INVOKABLE QString heading(const QString &article, const QString &anchor) const;
    // A few lines of Markdown, as the search service sends them.
    Q_INVOKABLE QVariant content(const QString &markdown) const;
    Q_INVOKABLE bool rightToLeft() const;
    bool windowRightToLeft() const;

    Q_INVOKABLE bool exists(const QString &article) const;
    Q_INVOKABLE QString title(const QString &article) const;

    struct File {
        QString path;
        QString folder;
    };
    File file(const QString &article) const;
    // Every article of a subject, by file name.
    QStringList names(const QString &subject) const;

private:
    void choose(const QStringList &languages);

    QString m_root;
    QString m_folder;
    QStringList m_folders;
};
