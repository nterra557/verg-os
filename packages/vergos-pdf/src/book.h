#pragma once

#include "booklayout.h"
#include "readingsource.h"

#include <QObject>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariant>

// The open book, one to a window like PdfDocument. It knows which page is
// showing, sets the sections as they are needed, and keeps the reader's
// place, bookmarks and choices of lettering and paper.
class Book : public QObject, public ReadingSource
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString title READ title NOTIFY loadedChanged)
    Q_PROPERTY(QString author READ author NOTIFY loadedChanged)
    Q_PROPERTY(QString path READ path NOTIFY loadedChanged)
    Q_PROPERTY(bool rightToLeft READ rightToLeft NOTIFY loadedChanged)
    // { title, level, section, at }, in order.
    Q_PROPERTY(QVariantList contents READ contents NOTIFY loadedChanged)

    Q_PROPERTY(int textSize READ textSize WRITE setTextSize NOTIFY settingChanged)
    // "book", "plain" or "clear".
    Q_PROPERTY(QString lettering READ lettering WRITE setLettering NOTIFY settingChanged)
    Q_PROPERTY(double spacing READ spacing WRITE setSpacing NOTIFY settingChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY settingChanged)
    // "white", "warm" or "dark".
    Q_PROPERTY(QString paper READ paper WRITE setPaper NOTIFY settingChanged)
    Q_PROPERTY(QColor paperColour READ paperColour NOTIFY settingChanged)
    Q_PROPERTY(QColor inkColour READ inkColour NOTIFY settingChanged)
    Q_PROPERTY(int smallestText READ smallestText CONSTANT)
    Q_PROPERTY(int largestText READ largestText CONSTANT)

    Q_PROPERTY(int section READ section NOTIFY placeChanged)
    // The first page showing, in its section.
    Q_PROPERTY(int page READ page NOTIFY placeChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY placeChanged)
    Q_PROPERTY(bool atStart READ atStart NOTIFY placeChanged)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY placeChanged)
    // How far through the whole book, 0 to 1.
    Q_PROPERTY(double fraction READ fraction NOTIFY placeChanged)
    // The line of the contents this page is under, or -1.
    Q_PROPERTY(int entry READ entry NOTIFY placeChanged)
    Q_PROPERTY(int minutesLeft READ minutesLeft NOTIFY placeChanged)
    // A link was followed, and there is somewhere to go back to.
    Q_PROPERTY(bool canReturn READ canReturn NOTIFY placeChanged)

    Q_PROPERTY(bool bookmarked READ bookmarked NOTIFY bookmarksChanged)
    // { section, at, text, title }, in the book's order.
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY marksChanged)
    Q_PROPERTY(int hitCount READ hitCount NOTIFY hitsChanged)
    Q_PROPERTY(int hit READ hit NOTIFY hitsChanged)

public:
    static Book *instance();
    static Book *create(QQmlEngine *, QJSEngine *);

    void show(const QString &path, std::shared_ptr<BookData> book);
    void close();

    bool loaded() const;
    QString title() const;
    QString author() const;
    QString path() const;
    bool rightToLeft() const;
    QVariantList contents() const;

    int textSize() const;
    void setTextSize(int size);
    QString lettering() const;
    void setLettering(const QString &lettering);
    double spacing() const;
    void setSpacing(double spacing);
    int columns() const;
    void setColumns(int columns);
    QString paper() const;
    void setPaper(const QString &paper);
    QColor paperColour() const;
    QColor inkColour() const;
    int smallestText() const;
    int largestText() const;

    int section() const;
    int page() const;
    int pageCount() const;
    bool atStart() const;
    bool atEnd() const;
    double fraction() const;
    int entry() const;
    int minutesLeft() const;
    bool canReturn() const;
    bool bookmarked() const;
    QVariantList bookmarks() const;
    QString selectedText() const;
    int hitCount() const;
    int hit() const;

    // The size of one page, and how many are side by side.
    Q_INVOKABLE void setRoom(int width, int height, int showing);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void toStart();
    Q_INVOKABLE void toEnd();
    Q_INVOKABLE void goTo(int section, int at);
    Q_INVOKABLE void goToFraction(double fraction);
    // The contents line a place that far through the book is under.
    Q_INVOKABLE QString titleAt(double fraction) const;
    // "" when it was a place in the book, the address when it is on the web.
    Q_INVOKABLE QString follow(const QString &link);
    Q_INVOKABLE void goBack();

    Q_INVOKABLE void toggleBookmark();
    Q_INVOKABLE void removeBookmark(int index);

    Q_INVOKABLE void find(const QString &text);
    Q_INVOKABLE void stepHit(int step);

    // Points are on the page `column` places from the first one showing.
    Q_INVOKABLE int placeAt(int column, const QPointF &point) const;
    Q_INVOKABLE QString linkAt(int column, const QPointF &point) const;
    Q_INVOKABLE void select(int from, int to);
    Q_INVOKABLE void selectWord(int at);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void copy() const;
    // For Read aloud: where to start, { section, from, to }.
    Q_INVOKABLE QVariantMap readingStart() const;
    // The piece being read, brought into view and marked; section -1 clears.
    Q_INVOKABLE void showReading(int section, int from, int to);

    Q_INVOKABLE void remember();

    int readingParts() const override;
    QVariantList readingPieces(int part, int first = 0, int last = -1) override;
    QString readingFile() const override;
    QString readingLanguage() const override;

    void paint(QPainter *painter, int column);
    int pageWidth() const { return m_width; }

Q_SIGNALS:
    void loadedChanged();
    void settingChanged();
    void placeChanged();
    void bookmarksChanged();
    void marksChanged();
    void hitsChanged();

private:
    explicit Book(QObject *parent = nullptr);

    struct Place {
        int section = 0;
        int at = 0;
    };

    std::shared_ptr<BookLayout> layout(int section) const;
    BookSetting setting() const;
    // Keeps the words that were at the top of the page there.
    void setAgain();
    void show(Place place);
    void setPage(int section, int page);
    void changed();
    qint64 before(int section) const;
    qint64 absolute(const Place &place) const;
    Place placeOf(double fraction) const;
    int entryAt(const Place &place) const;
    int lastAt() const;

    std::shared_ptr<BookData> m_book;
    QString m_path;
    std::unique_ptr<Hyphens> m_hyphens;
    // The section showing and those either side, once set.
    mutable QList<std::shared_ptr<BookLayout>> m_layouts;
    QTimer m_ahead;
    QTimer m_keep;

    int m_textSize = 19;
    QString m_lettering;
    double m_spacing = 1.6;
    int m_columns = 2;
    QString m_paper;

    int m_width = 0;
    int m_height = 0;
    int m_showing = 1;
    int m_section = 0;
    int m_page = 0;
    // The place the page was turned to, which a change of size keeps.
    int m_at = 0;
    QList<Place> m_returns;

    QList<Place> m_bookmarks;
    struct Hit {
        int section;
        int at;
        int length;
    };
    QList<Hit> m_hits;
    int m_hit = -1;
    int m_selectFrom = 0;
    int m_selectTo = 0;
    int m_readSection = -1;
    int m_readFrom = 0;
    int m_readTo = 0;
};

// One page of the book, drawn on the paper behind it.
class BookPage : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    // 0 for the first page showing, 1 for the one after.
    Q_PROPERTY(int column MEMBER m_column NOTIFY columnChanged)

public:
    explicit BookPage(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void columnChanged();

private:
    int m_column = 0;
};
