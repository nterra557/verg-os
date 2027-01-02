#pragma once

#include "markdown.h"

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <QQuickTextDocument>
#include <QTextCursor>
#include <QTextTable>
#include <QTimer>
#include <QVariantList>

// Lays a guide out in the document of the TextEdit it is given, so the whole
// article is one text: a selection runs through headings, lists and tables,
// and the document only draws what is in view. What a text document can't
// draw well (key caps, the panels behind notes and code, the lines between a
// table's rows, the ring round a focused link) is told to QML as places, and
// drawn behind the text there. Headings and links are among them, so a
// screen reader and Tab have something to land on.
class GuideText : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(QQuickTextDocument *document MEMBER m_document NOTIFY changed)
    Q_PROPERTY(QVariant content READ content WRITE setContent NOTIFY changed)
    Q_PROPERTY(qreal width MEMBER m_width NOTIFY widthChanged)
    Q_PROPERTY(bool rightToLeft MEMBER m_rightToLeft NOTIFY changed)
    Q_PROPERTY(qreal size MEMBER m_size NOTIFY changed)
    Q_PROPERTY(QString family MEMBER m_family NOTIFY changed)
    Q_PROPERTY(int strong MEMBER m_strong NOTIFY changed)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY changed)
    Q_PROPERTY(QColor muted MEMBER m_muted NOTIFY changed)
    Q_PROPERTY(QColor link MEMBER m_link NOTIFY changed)
    // Sections ("" is the text before the first heading) that end with a
    // Show me button; room is left for it.
    Q_PROPERTY(QStringList shows MEMBER m_shows NOTIFY changed)

    // Places, each with x, y, width and height.
    Q_PROPERTY(QVariantList panels READ panels NOTIFY arranged)
    Q_PROPERTY(QVariantList rules READ rules NOTIFY arranged)
    Q_PROPERTY(QVariantList chips READ chips NOTIFY arranged)
    Q_PROPERTY(QVariantList links READ links NOTIFY arranged)
    Q_PROPERTY(QVariantList headings READ headings NOTIFY arranged)
    Q_PROPERTY(QVariantList buttons READ buttons NOTIFY arranged)
    Q_PROPERTY(QVariantList hits READ hits NOTIFY hitsChanged)

public:
    explicit GuideText(QObject *parent = nullptr);

    QVariant content() const { return QVariant::fromValue(m_content); }
    void setContent(const QVariant &content);

    QVariantList panels() const { return m_panels; }
    QVariantList rules() const { return m_rules; }
    QVariantList chips() const { return m_chips; }
    QVariantList links() const { return m_links; }
    QVariantList headings() const { return m_headings; }
    QVariantList buttons() const { return m_buttons; }
    QVariantList hits() const { return m_hits; }

    // Lights every place these words are; hits has one entry for each, with
    // where it starts and how long it is.
    Q_INVOKABLE void find(const QString &words);
    // The text alone: a guide's colours belong to the app's theme, and would
    // be white on white in a letter.
    Q_INVOKABLE void copy(int start, int end) const;
    Q_INVOKABLE QString plain(int start, int end) const;

    void classBegin() override {}
    void componentComplete() override;
    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void changed();
    void widthChanged();
    void arranged();
    void hitsChanged();

private:
    struct Fitted {
        QPointer<QTextTable> table;
        QList<qreal> least;
        QList<qreal> natural;
    };

    void build();
    void arrange();
    void fit();
    void write(QTextCursor &cursor, const Markdown::Blocks &blocks, bool &fresh, qreal inset);
    void start(QTextCursor &cursor, bool &fresh, const QTextBlockFormat &format) const;
    void write(QTextCursor &cursor, const Markdown::Runs &runs, const QTextCharFormat &base);
    QTextTable *panel(QTextCursor &cursor, bool &fresh, qreal padding);
    void showButton(QTextCursor &cursor, bool &fresh, const QString &section);
    QTextBlockFormat paragraph(qreal top, qreal bottom) const;
    QTextCharFormat plainFormat() const;
    QPair<qreal, qreal> widths(const Markdown::Runs &runs, bool strong) const;
    QList<QRectF> places(int start, int length) const;
    QTextDocument *text() const { return m_document ? m_document->textDocument() : nullptr; }

    QPointer<QQuickTextDocument> m_document;
    Markdown::Blocks m_content;
    qreal m_width = 0;
    bool m_rightToLeft = false;
    qreal m_size = 14;
    QString m_family;
    int m_strong = 600;
    QColor m_ink = Qt::black;
    QColor m_muted = Qt::darkGray;
    QColor m_link = Qt::blue;
    QStringList m_shows;

    QList<Fitted> m_tables;
    QHash<int, QTextList *> m_lists;
    int m_runs = 0;
    bool m_complete = false;
    QTimer m_rebuild;
    QTimer m_rearrange;

    QVariantList m_panels;
    QVariantList m_rules;
    QVariantList m_chips;
    QVariantList m_links;
    QVariantList m_headings;
    QVariantList m_buttons;
    QVariantList m_hits;
};
